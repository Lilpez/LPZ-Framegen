/* LPZ Framegen bench - vkrun: runs a sequence of compute passes (the same GLSL as on the PS5, compiled to SPIR-V with
 * glslangValidator) on any Vulkan GPU of the PC, from a small job file. Used by bench.py.
 *
 * Job file, one command per line ('#' comments):
 *   image  NAME W H FMT [file]    FMT: rgba8 | rgba16f | rg32f | rg16f | r32f   (file: raw, tightly packed rows)
 *   buffer NAME BYTES [file]      storage buffer, zero-filled unless a file is given
 *   pass   SPV GX GY PUSH BINDS [spec=a,b,..]   PUSH: comma-separated int32 (or '-'); BINDS: comma-separated, one per binding
 *                                 S = sampler (clamp to edge, linear), C:name = combined image sampler, T:name = sampled image,
 *                                 I:name = storage image, B:name = storage buffer
 *   save   NAME file              raw copy of an image or buffer
 * All passes run in order in one command buffer, with a full barrier between them (as LPZ does on the PS5).
 * Build: clang vkrun.c -I$VULKAN_SDK/Include -L$VULKAN_SDK/Lib -lvulkan-1 -o vkrun.exe
 * GPL-3.0-or-later, like the rest of LPZ Framegen. */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CK(x) do { VkResult _r = (x); if (_r != VK_SUCCESS) { fprintf(stderr, "%s:%d %s = %d\n", __FILE__, __LINE__, #x, _r); exit(1); } } while (0)
#define MAXR 128
#define MAXP 256
#define MAXB 16

static VkDevice dev; static VkPhysicalDevice phys; static VkQueue queue; static uint32_t qfam;
static VkPhysicalDeviceMemoryProperties memp;

struct res { char name[64]; int is_img; uint32_t w, h, bpp, layers; VkFormat fmt; VkImage img; VkImageView view; VkBuffer buf;
             VkDeviceMemory mem; VkDeviceSize bytes; char init[512]; };
struct pass { char spv[512]; uint32_t gx, gy, npush; int32_t push[32]; int nb; char btype[MAXB]; int bres[MAXB]; uint32_t nspec, spec[16]; };
static struct res R[MAXR]; static int nr;
static struct pass P[MAXP]; static int np;
static struct { int r; char file[512]; } SV[MAXR]; static int nsv;

static int find_res(const char *n) { for (int i = 0; i < nr; i++) if (!strcmp(R[i].name, n)) return i; fprintf(stderr, "unknown resource %s\n", n); exit(1); }
static uint32_t memtype(uint32_t bits, VkMemoryPropertyFlags want) {
  for (uint32_t i = 0; i < memp.memoryTypeCount; i++) if ((bits & (1u << i)) && (memp.memoryTypes[i].propertyFlags & want) == want) return i;
  fprintf(stderr, "no memory type\n"); exit(1);
}
static void *read_file(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) { fprintf(stderr, "cannot open %s\n", p); exit(1); }
  fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
  void *b = malloc(*n ? *n : 1); if (fread(b, 1, *n, f) != *n) { fprintf(stderr, "read %s\n", p); exit(1); } fclose(f); return b;
}
static void mkbuf(VkDeviceSize n, VkBufferUsageFlags use, VkMemoryPropertyFlags props, VkBuffer *b, VkDeviceMemory *m) {
  VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bi.size = n; bi.usage = use;
  CK(vkCreateBuffer(dev, &bi, NULL, b));
  VkMemoryRequirements rq; vkGetBufferMemoryRequirements(dev, *b, &rq);
  VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize = rq.size; ai.memoryTypeIndex = memtype(rq.memoryTypeBits, props);
  CK(vkAllocateMemory(dev, &ai, NULL, m)); CK(vkBindBufferMemory(dev, *b, *m, 0));
}
/* splits s at commas in place: up to max pieces */
static int split(char *s, char **out, int max) {
  int k = 0; while (*s && k < max) { out[k++] = s; char *c = strchr(s, ','); if (!c) break; *c = 0; s = c + 1; } return k;
}
static void parse(const char *path) {
  size_t n; char *txt = read_file(path, &n); txt = realloc(txt, n + 1); txt[n] = 0;
  for (char *line = txt, *next; line && *line; line = next) {
    next = strchr(line, '\n'); if (next) *next++ = 0;
    char *cr = strchr(line, '\r'); if (cr) *cr = 0;
    char a[8][512] = {{0}}; int k = sscanf(line, "%511s %511s %511s %511s %511s %511s %511s %511s", a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    if (k <= 0 || a[0][0] == '#') continue;
    if (!strcmp(a[0], "image")) {
      struct res *r = &R[nr++]; strcpy(r->name, a[1]); r->is_img = 1; r->w = atoi(a[2]); r->h = atoi(a[3]);
      if (!strcmp(a[4], "rgba8")) { r->fmt = VK_FORMAT_R8G8B8A8_UNORM; r->bpp = 4; }
      else if (!strcmp(a[4], "rgba16f")) { r->fmt = VK_FORMAT_R16G16B16A16_SFLOAT; r->bpp = 8; }
      else if (!strcmp(a[4], "rg32f")) { r->fmt = VK_FORMAT_R32G32_SFLOAT; r->bpp = 8; }
      else if (!strcmp(a[4], "r32f")) { r->fmt = VK_FORMAT_R32_SFLOAT; r->bpp = 4; }
      else if (!strcmp(a[4], "rg16f")) { r->fmt = VK_FORMAT_R16G16_SFLOAT; r->bpp = 4; }
      else { fprintf(stderr, "format %s\n", a[4]); exit(1); }
      r->layers = 1;
      for (int i = 5; i < k; i++) { if (!strncmp(a[i], "layers=", 7)) r->layers = atoi(a[i] + 7); else strcpy(r->init, a[i]); }
      r->bytes = (VkDeviceSize)r->w * r->h * r->bpp * r->layers;
    } else if (!strcmp(a[0], "buffer")) {
      struct res *r = &R[nr++]; strcpy(r->name, a[1]); r->bytes = strtoull(a[2], NULL, 0); if (k > 3) strcpy(r->init, a[3]);
    } else if (!strcmp(a[0], "pass")) {
      struct pass *p = &P[np++]; strcpy(p->spv, a[1]); p->gx = atoi(a[2]); p->gy = atoi(a[3]);
      char *t[32]; int c;
      if (strcmp(a[4], "-")) { c = split(a[4], t, 32); for (int i = 0; i < c; i++) p->push[p->npush++] = (int32_t)strtoll(t[i], NULL, 0); }
      c = split(a[5], t, MAXB);
      for (int i = 0; i < c; i++) { p->btype[p->nb] = t[i][0]; p->bres[p->nb] = t[i][0] == 'S' ? -1 : find_res(t[i] + 2); p->nb++; }
      if (k > 6 && !strncmp(a[6], "spec=", 5)) { c = split(a[6] + 5, t, 16); for (int i = 0; i < c; i++) p->spec[p->nspec++] = (uint32_t)strtoul(t[i], NULL, 0); }
    } else if (!strcmp(a[0], "save")) { SV[nsv].r = find_res(a[1]); strcpy(SV[nsv].file, a[2]); nsv++; }
    else { fprintf(stderr, "unknown command: %s\n", line); exit(1); }
  }
}
int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: vkrun job.txt\n"); return 2; }
  parse(argv[1]);
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.apiVersion = VK_API_VERSION_1_1;
  VkInstanceCreateInfo ii = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ii.pApplicationInfo = &app;
  VkInstance inst; CK(vkCreateInstance(&ii, NULL, &inst));
  uint32_t nd = 8; VkPhysicalDevice pds[8]; CK(vkEnumeratePhysicalDevices(inst, &nd, pds));
  phys = pds[0];
  for (uint32_t i = 0; i < nd; i++) { VkPhysicalDeviceProperties pp; vkGetPhysicalDeviceProperties(pds[i], &pp); if (pp.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { phys = pds[i]; break; } }
  { VkPhysicalDeviceProperties pp; vkGetPhysicalDeviceProperties(phys, &pp); fprintf(stderr, "vkrun: %s\n", pp.deviceName); }
  vkGetPhysicalDeviceMemoryProperties(phys, &memp);
  uint32_t nq = 16; VkQueueFamilyProperties qf[16]; vkGetPhysicalDeviceQueueFamilyProperties(phys, &nq, qf);
  for (qfam = 0; qfam < nq && !(qf[qfam].queueFlags & VK_QUEUE_COMPUTE_BIT); qfam++) ;
  float prio = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qi.queueFamilyIndex = qfam; qi.queueCount = 1; qi.pQueuePriorities = &prio;
  VkPhysicalDeviceFeatures feat = {0}; feat.shaderStorageImageWriteWithoutFormat = VK_TRUE;
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi; di.pEnabledFeatures = &feat;
  CK(vkCreateDevice(phys, &di, NULL, &dev)); vkGetDeviceQueue(dev, qfam, 0, &queue);

  VkCommandPoolCreateInfo ci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; ci.queueFamilyIndex = qfam;
  VkCommandPool pool; CK(vkCreateCommandPool(dev, &ci, NULL, &pool));
  VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; cai.commandPool = pool; cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount = 1;
  VkCommandBuffer cb; CK(vkAllocateCommandBuffers(dev, &cai, &cb));
  VkCommandBufferBeginInfo cbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  CK(vkBeginCommandBuffer(cb, &cbi));

  /* resources + one staging buffer per resource (upload and download) */
  VkBuffer stg[MAXR]; VkDeviceMemory stgm[MAXR];
  for (int i = 0; i < nr; i++) {
    struct res *r = &R[i];
    mkbuf(r->bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &stg[i], &stgm[i]);
    void *m; CK(vkMapMemory(dev, stgm[i], 0, r->bytes, 0, &m)); memset(m, 0, r->bytes);
    if (r->init[0]) { size_t n; void *d = read_file(r->init, &n); if (n != r->bytes) { fprintf(stderr, "%s: file %zu bytes, expected %llu\n", r->name, n, (unsigned long long)r->bytes); return 1; } memcpy(m, d, n); free(d); }
    vkUnmapMemory(dev, stgm[i]);
    if (r->is_img) {
      VkImageCreateInfo im = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; im.imageType = VK_IMAGE_TYPE_2D; im.format = r->fmt; im.extent = (VkExtent3D){r->w, r->h, 1};
      im.mipLevels = 1; im.arrayLayers = r->layers; im.samples = VK_SAMPLE_COUNT_1_BIT; im.tiling = VK_IMAGE_TILING_OPTIMAL;
      im.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
      CK(vkCreateImage(dev, &im, NULL, &r->img));
      VkMemoryRequirements rq; vkGetImageMemoryRequirements(dev, r->img, &rq);
      VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize = rq.size; ai.memoryTypeIndex = memtype(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
      CK(vkAllocateMemory(dev, &ai, NULL, &r->mem)); CK(vkBindImageMemory(dev, r->img, r->mem, 0));
      VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = r->img; vi.viewType = r->layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D; vi.format = r->fmt;
      vi.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, r->layers};
      CK(vkCreateImageView(dev, &vi, NULL, &r->view));
      VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
      b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = r->img; b.subresourceRange = vi.subresourceRange;
      b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
      VkBufferImageCopy c = {0}; c.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, r->layers}; c.imageExtent = im.extent;
      vkCmdCopyBufferToImage(cb, stg[i], r->img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    } else {
      mkbuf(r->bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &r->buf, &r->mem);
      VkBufferCopy c = {0, 0, r->bytes}; vkCmdCopyBuffer(cb, stg[i], r->buf, 1, &c);
    }
  }
  VkMemoryBarrier full = {VK_STRUCTURE_TYPE_MEMORY_BARRIER}; full.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; full.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &full, 0, NULL, 0, NULL);

  VkSamplerCreateInfo si = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; si.magFilter = si.minFilter = VK_FILTER_LINEAR;
  si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VkSampler samp; CK(vkCreateSampler(dev, &si, NULL, &samp));
  VkDescriptorPoolSize ps[5] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAXP * MAXB}, {VK_DESCRIPTOR_TYPE_SAMPLER, MAXP * MAXB}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MAXP * MAXB},
                                {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, MAXP * MAXB}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, MAXP * MAXB}};
  VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; dpi.maxSets = MAXP; dpi.poolSizeCount = 5; dpi.pPoolSizes = ps;
  VkDescriptorPool dpool; CK(vkCreateDescriptorPool(dev, &dpi, NULL, &dpool));
  VkQueryPoolCreateInfo qpi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO}; qpi.queryType = VK_QUERY_TYPE_TIMESTAMP; qpi.queryCount = 2 * MAXP;
  VkQueryPool qp; CK(vkCreateQueryPool(dev, &qpi, NULL, &qp)); vkCmdResetQueryPool(cb, qp, 0, 2 * MAXP);

  for (int pi = 0; pi < np; pi++) {
    struct pass *p = &P[pi];
    size_t n; void *code = read_file(p->spv, &n);
    VkShaderModuleCreateInfo smi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; smi.codeSize = n; smi.pCode = code;
    VkShaderModule sm; CK(vkCreateShaderModule(dev, &smi, NULL, &sm)); free(code);
    VkDescriptorSetLayoutBinding lb[MAXB];
    for (int b = 0; b < p->nb; b++) {
      lb[b] = (VkDescriptorSetLayoutBinding){(uint32_t)b, 0, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL};
      lb[b].descriptorType = p->btype[b] == 'S' ? VK_DESCRIPTOR_TYPE_SAMPLER : p->btype[b] == 'C' ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : p->btype[b] == 'T' ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE :
                             p->btype[b] == 'I' ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; li.bindingCount = p->nb; li.pBindings = lb;
    VkDescriptorSetLayout dsl; CK(vkCreateDescriptorSetLayout(dev, &li, NULL, &dsl));
    VkPushConstantRange pr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 128};
    VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; pli.setLayoutCount = 1; pli.pSetLayouts = &dsl; pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
    VkPipelineLayout pl; CK(vkCreatePipelineLayout(dev, &pli, NULL, &pl));
    VkComputePipelineCreateInfo cpi = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    VkSpecializationMapEntry sme[16]; for (uint32_t i = 0; i < p->nspec; i++) sme[i] = (VkSpecializationMapEntry){i, i * 4, 4};
    VkSpecializationInfo spi = {p->nspec, sme, p->nspec * 4, p->spec};
    cpi.stage = (VkPipelineShaderStageCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_COMPUTE_BIT, sm, "main", p->nspec ? &spi : NULL};
    cpi.layout = pl; VkPipeline pipe; CK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cpi, NULL, &pipe));
    VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO}; dai.descriptorPool = dpool; dai.descriptorSetCount = 1; dai.pSetLayouts = &dsl;
    VkDescriptorSet ds; CK(vkAllocateDescriptorSets(dev, &dai, &ds));
    VkWriteDescriptorSet w[MAXB]; VkDescriptorImageInfo dii[MAXB]; VkDescriptorBufferInfo dbi[MAXB];
    for (int b = 0; b < p->nb; b++) {
      w[b] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w[b].dstSet = ds; w[b].dstBinding = b; w[b].descriptorCount = 1; w[b].descriptorType = lb[b].descriptorType;
      if (p->btype[b] == 'S') { dii[b] = (VkDescriptorImageInfo){samp, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED}; w[b].pImageInfo = &dii[b]; }
      else if (p->btype[b] == 'C') { dii[b] = (VkDescriptorImageInfo){samp, R[p->bres[b]].view, VK_IMAGE_LAYOUT_GENERAL}; w[b].pImageInfo = &dii[b]; }
      else if (p->btype[b] == 'B') { dbi[b] = (VkDescriptorBufferInfo){R[p->bres[b]].buf, 0, VK_WHOLE_SIZE}; w[b].pBufferInfo = &dbi[b]; }
      else { dii[b] = (VkDescriptorImageInfo){VK_NULL_HANDLE, R[p->bres[b]].view, VK_IMAGE_LAYOUT_GENERAL}; w[b].pImageInfo = &dii[b]; }
    }
    vkUpdateDescriptorSets(dev, p->nb, w, 0, NULL);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, NULL);
    int32_t push[32] = {0}; memcpy(push, p->push, sizeof push);
    vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 128, push);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp, 2 * pi);
    vkCmdDispatch(cb, p->gx, p->gy, 1);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, 2 * pi + 1);
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &full, 0, NULL, 0, NULL);
  }
  for (int s = 0; s < nsv; s++) {
    struct res *r = &R[SV[s].r];
    if (r->is_img) { VkBufferImageCopy c = {0}; c.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, r->layers}; c.imageExtent = (VkExtent3D){r->w, r->h, 1};
                     vkCmdCopyImageToBuffer(cb, r->img, VK_IMAGE_LAYOUT_GENERAL, stg[SV[s].r], 1, &c); }
    else { VkBufferCopy c = {0, 0, r->bytes}; vkCmdCopyBuffer(cb, r->buf, stg[SV[s].r], 1, &c); }
  }
  CK(vkEndCommandBuffer(cb));
  VkSubmitInfo sub = {VK_STRUCTURE_TYPE_SUBMIT_INFO}; sub.commandBufferCount = 1; sub.pCommandBuffers = &cb;
  CK(vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE)); CK(vkQueueWaitIdle(queue));
  VkPhysicalDeviceProperties pp; vkGetPhysicalDeviceProperties(phys, &pp);
  uint64_t ts[2 * MAXP]; if (np) CK(vkGetQueryPoolResults(dev, qp, 0, 2 * np, sizeof ts, ts, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
  for (int pi = 0; pi < np; pi++) printf("pass %d %s %.3f ms\n", pi, P[pi].spv, (ts[2 * pi + 1] - ts[2 * pi]) * pp.limits.timestampPeriod / 1e6);
  for (int s = 0; s < nsv; s++) {
    struct res *r = &R[SV[s].r]; void *m; CK(vkMapMemory(dev, stgm[SV[s].r], 0, r->bytes, 0, &m));
    FILE *f = fopen(SV[s].file, "wb"); if (!f) { fprintf(stderr, "cannot write %s\n", SV[s].file); return 1; }
    fwrite(m, 1, r->bytes, f); fclose(f); vkUnmapMemory(dev, stgm[SV[s].r]);
  }
  return 0;
}
