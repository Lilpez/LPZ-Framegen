#ifndef LPZ_TEXTURE_CACHE_H
#define LPZ_TEXTURE_CACHE_H

#include <stdint.h>

#define LPZ_TEXTURE_CACHE "/data/lpz/reattach_cache.bin"
#define LPZ_TEXTURE_CACHE_TMP "/data/lpz/reattach_cache.bin.tmp"
#define LPZ_CACHE_MAGIC UINT64_C(0x3148434143584554)
#define LPZ_CACHE_VERSION 1u
#define LPZ_CACHE_TEXTURES 9

struct lpz_texture_cache {
  uint64_t magic, b0, b1, dp_good;
  uint32_t version, size, pid, fmt, reset, started;
  uint64_t addr[LPZ_CACHE_TEXTURES], descriptor_at[LPZ_CACHE_TEXTURES];
  uint32_t w[LPZ_CACHE_TEXTURES], h[LPZ_CACHE_TEXTURES], sw[LPZ_CACHE_TEXTURES];
  uint32_t texture_fmt[LPZ_CACHE_TEXTURES], n[LPZ_CACHE_TEXTURES];
  uint32_t desc[LPZ_CACHE_TEXTURES][8], count[2];
};

static inline int lpz_texture_cache_matches(const struct lpz_texture_cache *c, uint32_t pid,
                                            uint64_t b0, uint64_t b1, uint32_t fmt, uint32_t reset) {
  return c->magic == LPZ_CACHE_MAGIC && c->version == LPZ_CACHE_VERSION &&
         c->size == sizeof *c && c->pid == pid && pid && c->started == 1 &&
         b0 && b1 && c->b0 == b0 && c->b1 == b1 && c->fmt == fmt &&
         (fmt == 24 || fmt == 28) && !reset && c->reset == reset &&
         c->addr[0] && c->addr[1] && c->w[0] && c->h[0] && c->w[1] && c->h[1] &&
         c->count[0] >= 30 && c->count[1] >= 60;
}

#endif
