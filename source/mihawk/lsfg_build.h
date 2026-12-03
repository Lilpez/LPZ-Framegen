/* LPZ Framegen - modo Lossless (LSFG): monta codigo, tabelas de descritores e listas de comandos
 * a partir das sequencias geradas pelo fg/lsfg/mklsfg.py (shaders do Lossless.dll do jogador).
 * Tres escalas de fluxo (50/65/75% de 4K). Incluido em main.c depois de tdesc/sh/barrier/upload. */
#pragma once
#ifdef NO_LSFG
/* versao de distribuicao: so o MihawkGen (nenhum shader do Lossless.dll no programa). Os outros tipos ficam vazios,
 * e o menu/config nunca os escolhem. */
#include "../lsfg/lsfg_types.h"
static const struct lp_pipe LP50, LP65, LP75, LQ50, LPCAP, VGP, LH50;
static struct lp_pipe LG50;   /* Lossless + Guard: vazio ate o pacote do jogador ser carregado (lp_pack_load) */
/* Carrega /data/lpz/lossless.pack (gerado no PC a partir do Lossless.dll do proprio jogador). 1 = pronto. */
static int lp_pack_load(const char *path, char *why, size_t whysz) {
  FILE *pf = fopen(path, "rb"); if (!pf) { snprintf(why, whysz, "no file"); return 0; }
  fseek(pf, 0, SEEK_END); long sz = ftell(pf); fseek(pf, 0, SEEK_SET);
  if (sz < (long)sizeof(struct lp_pack_head) || sz > (8 << 20)) { fclose(pf); snprintf(why, whysz, "bad size %ld", sz); return 0; }
  unsigned char *b = malloc((size_t)sz); if (!b || fread(b, 1, (size_t)sz, pf) != (size_t)sz) { fclose(pf); free(b); snprintf(why, whysz, "read error"); return 0; }
  fclose(pf);
  struct lp_pack_head h; memcpy(&h, b, sizeof h);
  if (memcmp(h.magic, LPZ_PACK_MAGIC, 8)) { free(b); snprintf(why, whysz, "not a Lossless pack"); return 0; }
  if (h.abi != LPZ_PACK_ABI) { free(b); snprintf(why, whysz, "pack version %u, this LPZ needs %u", h.abi, LPZ_PACK_ABI); return 0; }
  #define AL4(x) (((x) + 3u) & ~3u)
  uint64_t need = sizeof h + (uint64_t)h.nkernels * sizeof(struct lp_kernel) + (uint64_t)h.nimages * sizeof(struct lp_image) + (uint64_t)h.npasses * sizeof(struct lp_pass)
                  + AL4((uint64_t)h.nhipatch * 4) + AL4((uint64_t)h.consts_len) + AL4((uint64_t)h.code_len);
  if (!h.nkernels || !h.npasses || h.nkernels > 256 || h.nimages > 4096 || h.npasses > 4096 || need != (uint64_t)sz || h.total > (160ULL << 20)) { free(b); snprintf(why, whysz, "corrupt pack"); return 0; }
  unsigned char *q = b + sizeof h;
  LG50.kernels = (const struct lp_kernel *)q; q += h.nkernels * sizeof(struct lp_kernel);
  LG50.images = (const struct lp_image *)q;   q += h.nimages * sizeof(struct lp_image);
  LG50.passes = (const struct lp_pass *)q;    q += h.npasses * sizeof(struct lp_pass);
  LG50.hipatch = (const uint32_t *)q;         q += AL4(h.nhipatch * 4);
  LG50.consts = q;                            q += AL4(h.consts_len);
  LG50.code = q;
  #undef AL4
  for (uint32_t i = 0; i < h.npasses; i++) if (LG50.passes[i].k >= h.nkernels || LG50.passes[i].nbind > 16) { free(b); memset(&LG50, 0, sizeof LG50); snprintf(why, whysz, "corrupt pack (pass %u)", i); return 0; }
  LG50.nkernels = h.nkernels; LG50.nimages = h.nimages; LG50.npasses = h.npasses; LG50.nhipatch = h.nhipatch; LG50.consts_len = h.consts_len; LG50.code_len = h.code_len;
  LG50.off_tables = h.off_tables; LG50.off_mark = h.off_mark; LG50.off_const = h.off_const; LG50.off_stream = h.off_stream; LG50.off_ui = h.off_ui; LG50.off_images = h.off_images; LG50.total = h.total;
  LG50.flow_w = h.flow_w; LG50.flow_h = h.flow_h; LG50.null_img = h.null_img; LG50.nvar = h.nvar; LG50.table_sz = h.table_sz; LG50.flow_pct = h.flow_pct;
  LG50.off_scratch = h.off_scratch; LG50.scr_waves = h.scr_waves; LG50.scr_wave = h.scr_wave; LG50.quality = h.quality;
  for (int i = 0; i < 8; i++) LG50.cap_img[i] = h.cap_img[i];
  LG50.cap_w = h.cap_w; LG50.cap_h = h.cap_h; LG50.cap_x = h.cap_x; LG50.cap_y = h.cap_y; LG50.need_ext = h.need_ext;
  snprintf(why, whysz, "ok: %u kernels, %u passes, %u bytes of code, %llu MiB", h.nkernels, h.npasses, h.code_len, (unsigned long long)(h.total >> 20));
  return 1;   /* (o buffer fica alocado: o pipe aponta para dentro dele) */
}
#else
#include "../lsfg/lsfg_pipe_lp50.h"
#include "../lsfg/lsfg_pipe_lp65.h"
#include "../lsfg/lsfg_pipe_lp75.h"
#include "../lsfg/lsfg_pipe_lq50.h"
#include "../lsfg/lsfg_pipe_lpcap.h"
#include "../lsfg/lsfg_pipe_vg.h"
#include "../lsfg/lsfg_pipe_lh50.h"
#include "../lsfg/lsfg_pipe_lg50.h"
#endif
#include "../lsfg/lsfg_pipe_mg.h"
/* tipos: 1..3 = performance 50/65/75%, 4 = qualidade 50% */
static const struct lp_pipe *const LP_PIPES[] = {&LP50, &LP65, &LP75, &LQ50, &LPCAP, &VGP, &LH50, &LG50, &MG};   /* 5 captura, 6 vetores do jogo, 7 hibrido, 8 Lossless + Guard */
#define LP_NPIPES 9   /* 9 = MihawkGen + Guard */
#define LP_NVAR 3
static const struct lp_pipe *g_lp = &MG;
/* (0019) contador de FPS: o passe (1 imagem de destino, 3 push) e a troca do codigo dele pelo novo (overlay_k.h) */
static int g_ovk = -1; static uint64_t g_ovk_off;
/* (0021) Guard: o passe (amostrador, 6 texturas, 2 buffers, o quadro gerado, o buffer do menu) e a troca pelo novo */
static int g_gdk = -1; static uint64_t g_gdk_off;
static int lp_is_guard(const struct lp_pass *p) { return p->nbind == 11 && p->type[9] == 'I' && p->ref[9] == -3 && p->ref[10] == -11 && p->ref[6] == -22; }
static int lp_is_ov(const struct lp_pass *p) { return g_lp->kernels[p->k].npush == 3 && p->nbind == 1 && p->type[0] == 'I'; }
/* nao mexe no quadro ANTERIOR por causa do contador: ele esta na tela enquanto a lista roda (era a piscada) */
/* (0027) menu do LPZ (texto ou painel): imagem de destino + buffer do menu (-11) */
static int lp_is_menu(const struct lp_pass *p) { return p->nbind >= 2 && p->type[0] == 'I' && p->type[1] == 'B' && p->ref[1] == -11; }
static int lp_ov_skip(const struct lp_pass *p) {
  if (p->mode == 4) return 0;
  if ((lp_is_ov(p) || lp_is_menu(p)) && p->ref[0] == -1) return 1;               /* contador/menu desenhados de novo no anterior */
  return g_lp->kernels[p->k].npush == 6 && p->nbind == 2 && p->ref[1] == -1;      /* boxcopy que limpava o anterior (contador e menu) */
}

static uint64_t lp_img_addr(int i) { return g_va + g_lp->off_images + g_lp->images[i].off; }

/* ---- (perf) piramide do quadro anterior reaproveitada ----
 * A lista de cada quadro refazia a piramide (down + pools) dos DOIS quadros, mas o ATUAL deste quadro e o ANTERIOR do
 * proximo. As imagens da piramide viram pares que trocam de papel com o buffer de tela: nas tabelas de k = 1 cada imagem
 * do lado "anterior" e trocada pela do lado "atual" (lp_phys). Assim a lista k grava a piramide do buffer k num lugar e a
 * lista seguinte (k ^ 1) le dali como a do anterior. Os passes do lado anterior ficam juntos numa secao da lista, que o blob
 * pula (NOP) quando a piramide guardada ainda vale (state.h: slot_pyr / pyr_ok). Sem o formato esperado: desligado. */
static int lp_t_slot(const struct lp_pass *p, uint32_t i);
#define LP_MAXIMG 256
static const struct lp_pipe *g_pyr_for; static int g_pyr_on;
static int16_t g_pyr_swap[LP_MAXIMG];
static uint8_t g_pyr_prev[4096 / 8];          /* passes que refazem a piramide do ANTERIOR (um bit por passe) */
static uint32_t g_pyr_first;                  /* 1o passe da piramide (onde a secao entra) */
static uint32_t g_pyr_sec[2], g_pyr_w0;       /* secao da ultima lista montada: posicao, tamanho (palavras) e a 1a palavra */
static int lp_pyr_isprev(uint32_t i) { return g_pyr_on && i < 4096 && ((g_pyr_prev[i >> 3] >> (i & 7)) & 1); }
static int lp_phys(int ref, int k) { return g_pyr_on && k == 1 && ref >= 0 && ref < LP_MAXIMG && g_pyr_swap[ref] >= 0 ? g_pyr_swap[ref] : ref; }
static void lp_pyr_prep(void) {
  if (g_pyr_for == g_lp) return;
  g_pyr_for = g_lp; g_pyr_on = 0;
  memset(g_pyr_swap, 0xff, sizeof g_pyr_swap); memset(g_pyr_prev, 0, sizeof g_pyr_prev);
  if (!g_pyr_cache || !g_lp->xpush || g_lp->nimages > LP_MAXIMG || g_lp->npasses > 4096) return;
  uint32_t first_t = g_lp->npasses;
  for (uint32_t i = 0; i < g_lp->npasses; i++) if (g_lp->passes[i].mode != 4 && lp_t_slot(&g_lp->passes[i], i) >= 0) { first_t = i; break; }
  /* um passe da piramide le so o seu lado (-1 anterior, -2 atual, ou imagens ja feitas desse lado) e grava UMA imagem nossa */
  uint8_t side[LP_MAXIMG]; memset(side, 0, sizeof side);   /* 1 anterior, 2 atual */
  uint32_t pl[2][32]; int out[2][32], n[2] = {0, 0};
  for (uint32_t i = 0; i < first_t; i++) { const struct lp_pass *p = &g_lp->passes[i];
    if (p->mode == 4 || p->cap != 2) continue;
    int sd = 0, o = -1, bad = 0;
    for (int j = 0; j < p->nbind; j++) { int r = p->ref[j]; char t = p->type[j];
      if (t == 'I') { if (r < 0 || r >= LP_MAXIMG || o >= 0) bad = 1; else o = r; }
      else if (t == 'S' || t == 'T') { int s2 = r == -1 ? 1 : r == -2 ? 2 : (r >= 0 && r < LP_MAXIMG) ? side[r] : 0;
        if (!s2 || (sd && s2 != sd)) bad = 1; else sd = s2; }
      else if (t != 'P') bad = 1; }
    if (bad || o < 0 || !sd || n[sd - 1] >= 32 || side[o]) return;
    side[o] = (uint8_t)sd; pl[sd - 1][n[sd - 1]] = i; out[sd - 1][n[sd - 1]++] = o; }
  if (!n[0] || n[0] != n[1]) return;
  for (int j = 0; j < n[0]; j++) {                  /* os pares tem que ser o mesmo passe com imagens iguais */
    const struct lp_pass *a = &g_lp->passes[pl[0][j]], *b = &g_lp->passes[pl[1][j]];
    const struct lp_image *ia = &g_lp->images[out[0][j]], *ib = &g_lp->images[out[1][j]];
    if (a->k != b->k || a->gx != b->gx || a->gy != b->gy || ia->size != ib->size || ia->w != ib->w || ia->h != ib->h ||
        ia->fmt != ib->fmt || ia->sw != ib->sw) return; }
  for (uint32_t i = 0; i < g_lp->npasses; i++) {   /* nenhum outro passe grava nelas */
    const struct lp_pass *p = &g_lp->passes[i]; int mine = 0;
    for (int s2 = 0; s2 < 2; s2++) for (int j = 0; j < n[s2]; j++) mine |= pl[s2][j] == i;
    if (mine) continue;
    for (int j = 0; j < p->nbind; j++) { int r = p->ref[j];
      if (r >= 0 && r < LP_MAXIMG && side[r] && (p->type[j] == 'I' || p->type[j] == 'B')) return; } }
  for (int j = 0; j < n[0]; j++) {
    g_pyr_swap[out[0][j]] = (int16_t)out[1][j]; g_pyr_swap[out[1][j]] = (int16_t)out[0][j];
    g_pyr_prev[pl[0][j] >> 3] |= (uint8_t)(1u << (pl[0][j] & 7)); }
  g_pyr_first = pl[0][0] < pl[1][0] ? pl[0][0] : pl[1][0];
  g_pyr_on = 1;
}
/* (perf) copia (boxcopy, 6 push) para uma imagem que nenhum passe emitido le depois: trabalho perdido. Era o recorte limpo
 * embaixo do contador e do menu (1200x1464), salvo a cada quadro para a restauracao do anterior, que nao roda mais (0019) */
static int lp_box_dead(uint32_t i) {
  const struct lp_pass *p = &g_lp->passes[i];
  if (g_lp->kernels[p->k].npush != 6 || p->nbind != 2 || p->type[1] != 'I' || p->ref[1] < 0) return 0;
  int x = p->ref[1];
  for (uint32_t q = 0; q < g_lp->npasses; q++) { const struct lp_pass *o = &g_lp->passes[q];
    if (q == i || (o->mode != 4 && lp_ov_skip(o))) continue;                                   /* nunca emitido */
    if (g_lp->kernels[o->k].npush == 6 && o->nbind == 2 && o->type[1] == 'I' && o->ref[1] == x) continue;   /* outra copia igual */
    for (int j = 0; j < o->nbind; j++) if (o->ref[j] == x && o->type[j] != 'P' && o->type[j] != 'U') return 0;
  }
  return 1;
}
/* ---- (perf) sincronizacao entre passes ----
 * Antes, depois de CADA passe: CS_PARTIAL_FLUSH + RELEASE_MEM com o L2 gravado e invalidado + WAIT_REG_MEM (~65 vezes por
 * quadro; cada passe comecava com o cache frio). Agora: um passe so espera quando le ou grava o que um passe ainda em voo
 * grava (ou grava o que ele le), e a espera e CS_PARTIAL_FLUSH + ACQUIRE_MEM invalidando so K$/L0/GL1 (o mesmo que o RADV
 * usa entre compute shaders: as escritas vao para o L2, que e um so para a GPU). No fim da lista fica a espera completa
 * (o L2 vai para a memoria antes do flip). Memoria do jogo (telas, texturas) conta como um recurso so: pode haver alias. */
#define LS_MAX 48
static struct { int on, n, dirty; uint64_t lo[LS_MAX], hi[LS_MAX]; uint8_t w[LS_MAX]; } g_ls;
static void ls_range(int ref, char ty, int k, uint64_t *lo, uint64_t *hi) {
  if (ref >= 0 && ref < (int)g_lp->nimages) { const struct lp_image *im = &g_lp->images[lp_phys(ref, k)]; *lo = im->off; *hi = im->off + (im->size ? im->size : 1); }
  else if (ty == 'B') { *lo = 1ULL << 61; *hi = *lo + 1; }   /* buffer do menu (-11) */
  else { *lo = 1ULL << 62; *hi = *lo + 1; }                  /* memoria do jogo */
}
static uint32_t *ls_flush(uint32_t *at) {
  if (g_ls.dirty) {
    at[0] = 0xc0004600u; at[1] = 0x407u; at += 2;           /* EVENT_WRITE CS_PARTIAL_FLUSH: espera os passes em voo */
    at[0] = 0xc0065800u; at[1] = 0; at[2] = 0xffffffffu; at[3] = 0xffffffu; at[4] = 0; at[5] = 0; at[6] = 0xa;
    at[7] = (1u << 7) | (1u << 8) | (1u << 9); at += 8;    /* ACQUIRE_MEM: invalida K$, L0 e GL1 */
  }
  g_ls.n = 0; g_ls.dirty = 0; return at;
}
/* antes de emitir o passe p: espera se ele depende de algo em voo; depois registra o que ele usa */
static uint32_t *ls_pass(uint32_t *at, const struct lp_pass *p, int k) {
  if (!g_ls.on) return at;
  uint64_t lo[17], hi[17]; uint8_t w[17]; int m = 0, need = 0;   /* 16 ligacoes + transbordo */
  for (int j = 0; j < p->nbind && j < 16; j++) { char t = p->type[j]; if (t == 'P' || t == 'U') continue;
    ls_range(p->ref[j], t, k, &lo[m], &hi[m]); w[m] = t == 'I' || t == 'B'; m++; }   /* imagem/buffer de escrita: conta como gravado */
  if (g_lp->kernels[p->k].scratch) { lo[m] = 1ULL << 60; hi[m] = lo[m] + 1; w[m] = 1; m++; }   /* transbordo (Lossless qualidade): um passe por vez */
  for (int a = 0; a < m && !need; a++) for (int b = 0; b < g_ls.n; b++)
    if (lo[a] < g_ls.hi[b] && g_ls.lo[b] < hi[a] && (w[a] || g_ls.w[b])) { need = 1; break; }
  if (need || g_ls.n + m > LS_MAX) at = ls_flush(at);
  for (int a = 0; a < m; a++) { g_ls.lo[g_ls.n] = lo[a]; g_ls.hi[g_ls.n] = hi[a]; g_ls.w[g_ls.n] = w[a]; g_ls.n++; }
  g_ls.dirty = 1;
  return at;
}
static uint64_t g_gen2; static int g_dbl_tbl;   /* 4o buffer de tela (boot3 da Private); 1 = montando as tabelas da lista dupla */
/* texturas do jogo achadas na memoria (-20 vetores de movimento, -21 profundidade): lidas como 32_UINT */
#define NEXT 9   /* (7 e 8: diagnostico de HDR - os vetores lidos SEM compressao e com o descritor 0x6b) */   /* 0 vetores, 1 profundidade, 2..5 candidatas a cena sem HUD, 6 a outra candidata a profundidade */
static uint64_t g_ext_addr[NEXT]; static uint32_t g_ext_w[NEXT], g_ext_h[NEXT], g_ext_sw[NEXT], g_ext_desc[NEXT][8], g_ext_fmt[NEXT], g_ext_n[NEXT];
/* HDR: quais das nossas imagens RGBA8 guardam IMAGEM DE TELA (e por isso viram 2:10:10:10 como os buffers do jogo)?
 * No pipe do MihawkGen: todas (rascunho 4K, recortes; testado no PR #12). Nos pipes do Lossless: SO os recortes salvos
 * embaixo do contador/menu (os passes boxcopy, 2 ligacoes e 6 push) - as imagens internas do Lossless sao RGBA8 de
 * verdade (4 canais de 8 bits com dados da rede); em 10 bits o 4o canal ficava com 2 bits e o quadro saia chuviscado. */
static int lp_is_disp_img(int ref) {
  if (g_lp == &MG) return 1;
  for (uint32_t i = 0; i < g_lp->npasses; i++) { const struct lp_pass *p = &g_lp->passes[i];
    if (p->nbind == 2 && g_lp->kernels[p->k].npush == 6 && (p->ref[0] == ref || p->ref[1] == ref)) return 1; }
  return 0;
}
static void lp_image_desc(uint32_t *d, int ref, int k) {
  if (ref == -1) tdesc(d, g_game[1 - k], 3840, 2160, 1, g_disp_fmt, 27);       /* quadro anterior */
  else if (ref == -2) tdesc(d, g_game[k], 3840, 2160, 1, g_disp_fmt, 27);      /* quadro atual */
  else if (ref == -3) tdesc(d, g_dbl_tbl ? g_gen2 : g_gen, 3840, 2160, 1, g_disp_fmt, 27);   /* 3o buffer (quadro gerado); 4o nas tabelas da lista dupla */
  else if (ref <= -20 && ref > -20 - NEXT) {
    int e = -20 - ref;
    if (g_ext_addr[e]) { for (int j = 0; j < 8; j++) d[j] = g_ext_desc[e][j]; }   /* o descritor do proprio jogo (com a compressao) */
    else { const struct lp_image *im = &g_lp->images[g_lp->null_img]; tdesc(d, lp_img_addr(g_lp->null_img), im->w, im->h, 1, 20, im->sw); }
  }
  else { ref = lp_phys(ref, k);                       /* (perf) piramide: em k = 1 os lados anterior/atual trocam */
         const struct lp_image *im = &g_lp->images[ref]; uint32_t ly = im->fmt >> 16;   /* camadas nos bits altos do formato */
         uint32_t fmt = im->fmt & 0xffffu;
         if (g_hdr && fmt == 56) {          /* HDR: as nossas imagens de cor sao de 10 bits como os buffers de tela */
           int cap = 0; for (int j = 0; j < 8; j++) if (g_lp->cap_img[j] && g_lp->cap_img[j] == ref) cap = 1;   /* capturas: 8 bits (lidas no PC) */
           if (!cap && lp_is_disp_img(ref)) fmt = g_disp_fmt;
         }
         tdesc(d, lp_img_addr(ref), im->w, im->h, ly ? ly : 1, fmt, im->sw); }
}
/* layout do RADV: U (uniform) 16 B, P (sampler) 16 B, B (storage buffer) 16 B, T (sampled image) 64 B, I (storage image) 32 B;
 * imagens alinhadas a 32 B */
/* ordem do RADV (radv_descriptor_set.c): duas passadas; na 1a entram as ligacoes com o alinhamento "first"
 * (16 se a ULTIMA ligacao for imagem (32), senao 32), na 2a as outras; cada uma alinhada ao seu tamanho */
static void lp_build_table(uint32_t *t, const struct lp_pass *p, int k) {
  uint32_t at = 0;
  lp_pyr_prep();
  if (g_lp->kernels[p->k].psbc) {   /* shader compilado pelo psbc: tabela LPZ/psbc (bindings em ordem; T/P como imagem+sampler de 48) */
    for (int i = 0; i < p->nbind; i++) {
      char ty = p->type[i]; int ref = p->ref[i]; uint32_t *d = t + at / 4;
      if (ty == 'U') {
        uint64_t a = g_va + g_lp->off_const + (uint64_t)(-100 - ref) * 48;
        d[0] = (uint32_t)a; d[1] = (uint32_t)(a >> 32) & 0xffff; d[2] = 48; d[3] = 0x31016facu; at += 16;
      } else if (ty == 'B') {
        uint64_t a = ref >= 0 ? lp_img_addr(ref) : g_va + g_lp->off_ui; uint32_t sz = ref >= 0 ? g_lp->images[ref].size : 4096 + FONT_LEN;
        d[0] = (uint32_t)a; d[1] = (uint32_t)(a >> 32) & 0xffff; d[2] = sz; d[3] = 0x31016facu; at += 16;
      } else if (ty == 'P') {                             /* o sampler fica em +32 do bloco de 48 */
        uint32_t clamp = ref == 2 ? 2u : 6u; uint32_t *s = d + 8;
        for (int j = 0; j < 8; j++) d[j] = 0;
        s[0] = clamp | (clamp << 3) | (clamp << 6); s[1] = 0x00fff000u; s[2] = 0x09500000u; s[3] = ref == 1 ? (2u << 30) : 0u;
        at += 48;
      } else if (ty == 'T') { lp_image_desc(d, ref, k); for (int j = 8; j < 12; j++) d[j] = 0; at += 48; }
      else { lp_image_desc(d, ref, k); at += 32; }
    }
    return;
  }
  #define LP_ALIGN(c) (((c) == 'T' || (c) == 'I' || (c) == 'S') ? 32u : 16u)
  uint32_t first = p->nbind && LP_ALIGN(p->type[p->nbind - 1]) == 32u ? 16u : 32u;
  for (int pass = 0; pass < 2; pass++)
  for (int i = 0; i < p->nbind; i++) {
    char ty = p->type[i]; int ref = p->ref[i];
    if ((pass == 0) != (LP_ALIGN(ty) == first)) continue;
    if (ty == 'T' || ty == 'I' || ty == 'S') at = (at + 31) & ~31u;
    uint32_t *d = t + at / 4;
    if (ty == 'U') {                                    /* constantes do LSFG (48 bytes cada) */
      uint64_t a = g_va + g_lp->off_const + (uint64_t)(-100 - ref) * 48;
      d[0] = (uint32_t)a; d[1] = (uint32_t)(a >> 32) & 0xffff; d[2] = 48; d[3] = 0x31016facu; at += 16;
    } else if (ty == 'B') {                             /* buffer: do menu (texto + fonte) ou uma imagem nossa usada crua */
      uint64_t a = ref >= 0 ? lp_img_addr(ref) : g_va + g_lp->off_ui; uint32_t sz = ref >= 0 ? g_lp->images[ref].size : 4096 + FONT_LEN;
      d[0] = (uint32_t)a; d[1] = (uint32_t)(a >> 32) & 0xffff; d[2] = sz; d[3] = 0x31016facu; at += 16;
    } else if (ty == 'P') {                             /* sampler linear: 0 borda preta, 1 borda branca, 2 borda (edge) */
      uint32_t clamp = ref == 2 ? 2u : 6u;
      d[0] = clamp | (clamp << 3) | (clamp << 6);
      d[1] = 0x00fff000u; d[2] = 0x09500000u;
      d[3] = ref == 1 ? (2u << 30) : 0u;                /* BORDER_COLOR_TYPE: 0 preto transparente, 2 branco */
      at += 16;
    } else if (ty == 'T') { lp_image_desc(d, ref, k); for (int j = 8; j < 16; j++) d[j] = 0; at += 64; }
    else if (ty == 'S') {                               /* imagem + sampler juntos (MihawkGen): T# em +0, S# linear/clamp em +0x50 */
      lp_image_desc(d, ref, k); for (int j = 8; j < 20; j++) d[j] = 0;
      d[20] = 0x92u; d[21] = 0x00fff000u; d[22] = 0x09500000u; d[23] = 0; at += 0x60;
    }
    else { lp_image_desc(d, ref, k); at += 32; }
  }
}
static uint32_t *lp_emit(uint32_t *at, const struct lp_pass *p, uint64_t table, uint64_t mk, uint32_t val, const uint32_t *push, int npush) {
  struct lp_kernel ko; const struct lp_kernel *kk = &g_lp->kernels[p->k];
  if (g_ovk >= 0 && p->k == (uint32_t)g_ovk) { ko = *kk; ko.off = (uint32_t)g_ovk_off; ko.rsrc1 = OVK_R1; ko.rsrc2 = OVK_R2; kk = &ko; }   /* (0019) contador novo */
  else if (g_gdk >= 0 && p->k == (uint32_t)g_gdk) { ko = *kk; ko.off = (uint32_t)g_gdk_off; ko.rsrc1 = GDK_R1; ko.rsrc2 = GDK_R2; kk = &ko; }   /* (0021) Guard novo */
  uint64_t cva = g_va + kk->off;                         /* codigo no inicio da alocacao */
  uint32_t v[16];
  v[0] = kk->lx; v[1] = kk->ly; v[2] = kk->lz;           at = sh(at, 0xb81c, 3, v);
  v[0] = (uint32_t)(cva >> 8); v[1] = (uint32_t)(cva >> 40); at = sh(at, 0xb830, 2, v);
  v[0] = kk->rsrc1; v[1] = kk->rsrc2;                    at = sh(at, 0xb848, 2, v);
  v[0] = 0; v[1] = 0; v[2] = (uint32_t)table;
  if (kk->scratch) {                                     /* transbordo por buffer: base do scratch nos user SGPRs 0-1 */
    uint64_t sb = g_va + g_lp->off_scratch;
    v[0] = (uint32_t)sb; v[1] = ((uint32_t)(sb >> 32) & 0xffffu) | (1u << 31);   /* SWIZZLE_ENABLE */
  }
  int n = 3; for (int i = 0; i < npush; i++) v[n++] = push[i];
  g_push_at = at + 2 + 3;
  at = sh(at, 0xb900, n, v);
  at[0] = 0xc0000000u | (3u << 16) | (0x15u << 8);
  at[1] = p->gx; at[2] = p->gy; at[3] = 1; at[4] = 0x1u | 0x40u | 0x8000u; at += 5;
  if (g_ls.on) return at;                                /* (perf) a espera vem de ls_pass/ls_flush, so quando precisa */
  at[0] = 0xc0000000u | (0x46u << 8); at[1] = 0x407u; at += 2;
  return barrier(at, mk, val);
}
/* lista de um quadro: k = buffer atual, h = variante de historico (frame % 3); solo = so contador+menu */
/* relogio da GPU (64 bits) gravado quando o trabalho anterior termina: RELEASE_MEM com DATA_SEL = 3 */
static uint32_t *gpu_ts(uint32_t *at, uint64_t a) {
  at[0] = 0xc0000000u | (6u << 16) | (0x49u << 8); at[1] = (5u << 8) | 20u;
  at[2] = 0x60000000u; at[3] = (uint32_t)a; at[4] = (uint32_t)(a >> 32); at[5] = 0; at[6] = 0; at[7] = 0;
  return at + 8;
}
static int g_prof_pass[24], g_prof_n;   /* perfil por passe: indice do passe de cada marca */
static uint32_t lp_build_stream(uint32_t *w, int k, int h, int solo, uint32_t *ov, uint32_t *ovn, uint32_t *cap) {
  uint64_t mk = g_va + g_lp->off_mark;
  uint32_t *at = w, v[4], val = 0x1000;
  lp_pyr_prep();
  g_ls.on = g_sync_fast; g_ls.n = 0; g_ls.dirty = 0;    /* (perf) */
  g_pyr_sec[0] = g_pyr_sec[1] = 0;
  uint32_t cap_last = 0;                               /* ultimo passe da secao de captura (fecha a secao com a espera) */
  for (uint32_t i = 0; i < g_lp->npasses; i++) if (g_lp->passes[i].cap == 1 && solo == (g_lp->passes[i].mode == 4)) cap_last = i;
  at = barrier(at, mk, val++);
  if (!solo) at = gpu_ts(at, mk + 0x200);              /* tempo: comeco da nossa lista (o jogo ja terminou o quadro) */
  /* ACQUIRE_MEM: invalida os caches escalar (K$, onde ficam as tabelas de descritores), vetorial e GL1,
   * para valer na hora uma tabela refeita pelo injetor (ex.: texturas do jogo achadas depois) */
  at[0] = 0xc0065800u; at[1] = 0; at[2] = 0xffffffffu; at[3] = 0xffffffu; at[4] = 0; at[5] = 0; at[6] = 0xa; at[7] = (1u << 7) | (1u << 8) | (1u << 9); at += 8;
  v[0] = 0; v[1] = 0; v[2] = 0;                         at = sh(at, 0xb810, 3, v);
  v[0] = 0;                                             at = sh(at, 0xb854, 1, v);
  v[0] = 0;                                             at = sh(at, 0xb8a0, 1, v);
  v[0] = 0xffffffffu; v[1] = 0xffffffffu;               at = sh(at, 0xb858, 2, v);
  v[0] = 0; v[1] = 0;                                   at = sh(at, 0xb864, 2, v);
  v[0] = 0; v[1] = 0; v[2] = 0; v[3] = 0;               at = sh(at, 0xb890, 4, v);
  uint64_t save = mk + 0x100;                          /* COMPUTE_TMPRING_SIZE do jogo (guardado e devolvido) */
  if (g_lp->scr_wave && !solo) {
    at[0] = 0xc0044000u; at[1] = 0u | (5u << 8) | (1u << 20); at[2] = 0xb860u >> 2; at[3] = 0;
    at[4] = (uint32_t)save; at[5] = (uint32_t)(save >> 32); at += 6;            /* COPY_DATA registrador -> memoria */
    v[0] = g_lp->scr_waves | ((g_lp->scr_wave >> 10) << 12); at = sh(at, 0xb860, 1, v);
  }
  *ovn = 0; cap[0] = cap[1] = 0; int ts_mid = 0;
  /* (0019) contador no quadro ATUAL antes de tudo: o anterior ja tem o mesmo contador, a frame gen ve a caixa parada */
  if (!solo) { int got_ov = 0, got_mn = 0;   /* (0027) e o menu tambem: o primeiro de cada no quadro atual */
    for (uint32_t i = 0; i < g_lp->npasses; i++) { const struct lp_pass *p = &g_lp->passes[i];
      if (p->mode == 4 || p->ref[0] != -2) continue;
      int ovp = lp_is_ov(p), mn = !ovp && lp_is_menu(p);
      if ((!ovp || got_ov) && (!mn || got_mn)) continue;
      static const uint32_t z3[3] = {0, 0, 0};
      at = ls_pass(at, p, k);
      at = lp_emit(at, p, g_va + g_lp->off_tables + ((uint64_t)(k * LP_NVAR + h) * g_lp->npasses + i) * (uint64_t)g_lp->table_sz, mk, val++, z3, ovp ? 3 : (int)g_lp->kernels[p->k].npush);
      if (ovp) { got_ov = 1; if (*ovn < 3) ov[(*ovn)++] = (uint32_t)(g_push_at - w); } else got_mn = 1;
    } }
  for (uint32_t i = 0; i < g_lp->npasses; i++) {
    const struct lp_pass *p = &g_lp->passes[i];
    if (solo != (p->mode == 4)) continue;
    if (!solo && lp_ov_skip(p)) continue;   /* (0019) */
    if (p->mode == 8 && g_vg_stage >= 2) continue;
    if (p->mode == 9 && g_vg_stage < 2) continue;
    if (p->mode >= 5 && p->mode <= 7 && p->mode != 5 + h) continue;
    if (lp_box_dead(i)) continue;                        /* (perf) copia que ninguem le */
    if (!solo && g_pyr_on && i == g_pyr_first) {         /* (perf) secao: piramide do ANTERIOR (o blob pula quando ja existe) */
      at = ls_flush(at); uint32_t s0 = (uint32_t)(at - w);
      for (uint32_t j = i; j < g_lp->npasses; j++) if (lp_pyr_isprev(j)) { const struct lp_pass *q = &g_lp->passes[j];
        at = ls_pass(at, q, k);
        at = lp_emit(at, q, g_va + g_lp->off_tables + ((uint64_t)(k * LP_NVAR + h) * g_lp->npasses + j) * (uint64_t)g_lp->table_sz,
                     mk, val++, g_lp->xpush + 8 * j, (int)g_lp->kernels[q->k].npush); }
      at = ls_flush(at);
      if ((uint32_t)(at - w) - s0 >= 2) { g_pyr_sec[0] = s0; g_pyr_sec[1] = (uint32_t)(at - w) - s0; g_pyr_w0 = w[s0]; }
    }
    if (!solo && lp_pyr_isprev(i)) continue;              /* (perf) ja esta na secao */
    uint64_t table = g_va + g_lp->off_tables + ((uint64_t)(k * LP_NVAR + h) * g_lp->npasses + i) * (uint64_t)g_lp->table_sz;
    static const uint32_t zero3[3] = {0, 0, 0};
    int npush = (int)g_lp->kernels[p->k].npush;           /* overlay: 3 push (valores entram a cada quadro) */
    if (p->cap == 1 && !cap[0]) at = ls_flush(at);       /* (perf) a secao de captura (pulada com NOP) comeca sem nada em voo */
    at = ls_pass(at, p, k);                              /* (perf) espera so se depende de um passe em voo */
    if (!solo && !ts_mid && p->push[0] == 0xEEEE0001u) { at = gpu_ts(at, mk + 0x208); ts_mid = 1; }   /* tempo: comeco da parte com vetores */
    /* perfil por passe (30/11): relogio da GPU no comeco de cada passe a partir da parte com vetores (mk + 0x300...) */
    if (!solo && ts_mid && !p->cap && g_prof_n < 24) {
      int j = 0; while (j < g_prof_n && g_prof_pass[j] != (int)i) j++;
      if (j == g_prof_n) g_prof_pass[g_prof_n++] = (int)i;
      at = gpu_ts(at, mk + 0x300 + 8 * j);
    }
    if (p->cap == 2 && g_lp->xpush) { at = lp_emit(at, p, table, mk, val++, g_lp->xpush + 8 * i, npush); continue; }   /* MihawkGen: push fixos */
    if (p->cap && !cap[0]) cap[0] = (uint32_t)(at - w);              /* comeco da secao de captura */
    uint32_t pext[6] = {2560, 1440, 0, 0, 0, 0};
    if (npush > 0 && npush <= 6) for (int j = 0; j < npush; j++) {    /* tamanho da textura do jogo, trocado na hora */
      uint32_t v = p->push[j]; pext[j] = v == 0xEEEE0001u ? g_ext_w[0] : v == 0xEEEE0002u ? g_ext_h[0] : v;
    }
    if (npush == 2 && (p->push[0] & 0xffff0000u) == 0xEEEE0000u) at = lp_emit(at, p, table, mk, val++, pext, npush);
    else {
      pext[0] = p->push[0] ? p->push[0] : 2560; pext[1] = p->push[1] ? p->push[1] : 1440;   /* push fixo do passe */
      if (npush == 2 && p->ref[0] <= -20 && p->ref[0] >= -21 && !(p->push[0] & 0x80000000u)) {   /* bit 31: push fixo (gravacao) */ int e = -20 - p->ref[0]; if (g_ext_w[e]) { pext[0] = g_ext_w[e]; pext[1] = g_ext_h[e]; } }
      at = lp_emit(at, p, table, mk, val++, npush == 6 ? p->push : npush == 2 ? pext : zero3, npush);   /* boxcopy: 6 push fixos */
      if (npush == 3 && *ovn < 3) ov[(*ovn)++] = (uint32_t)(g_push_at - w);
    }
    if (p->cap) { if (i == cap_last) at = ls_flush(at);   /* (perf) a secao termina sem nada em voo (pulada ou nao) */
                  cap[1] = (uint32_t)(at - w) - cap[0]; }
  }
  if (g_ls.on) {                                       /* (perf) fim da lista: espera completa, com o L2 indo para a memoria (flip) */
    at[0] = 0xc0004600u; at[1] = 0x407u; at += 2;
    at = barrier(at, mk, val++); g_ls.n = 0; g_ls.dirty = 0;
  }
  g_ls.on = 0;                                         /* a lista dupla (lp_build_dbl) segue com a espera antiga */
  if (!solo) at = gpu_ts(at, mk + 0x210);              /* tempo: fim da nossa lista */
  if (g_lp->scr_wave && !solo) {                       /* LOAD_SH_REG: devolve o valor do jogo */
    at[0] = 0xc0035f00u; at[1] = (uint32_t)save; at[2] = (uint32_t)(save >> 32); at[3] = (0xb860u - 0xb000u) >> 2; at[4] = 1; at += 5;
  }
  return (uint32_t)(at - w);
}

/* ---- quadro extra (Private): lista dupla do MihawkGen ----
 * Quando o jogo atrasa, a tela precisaria repetir um quadro. A lista dupla gera DOIS: a rede roda com t = 1/3 (saida
 * no 3o buffer) e de novo com t = 2/3 (saida no 4o). A piramide (down/pool) e feita uma vez so. O Guard final (que
 * supoe t = 1/2) e a captura ficam de fora; o resto (HUD/menu nos quadros reais, profundidade salva) segue igual.
 * Tabelas: as normais (h = 0) e, para os passes que escrevem no quadro gerado, copias com o 4o buffer
 * (em va + MH_OFF_DBL_TABLES + (k * npasses + i) * table_sz). */
static int lp_binds(const struct lp_pass *p, int ref) { for (int j = 0; j < p->nbind; j++) if (p->ref[j] == ref) return 1; return 0; }
static int lp_t_slot(const struct lp_pass *p, uint32_t i) {    /* posicao do t no push fixo (-1: o passe nao usa t) */
  if (p->cap != 2 || !g_lp->xpush) return -1;
  const uint32_t *x = g_lp->xpush + 8 * i; uint32_t np = g_lp->kernels[p->k].npush;
  if (np == 6 && x[3] == 0x3f000000u) return 3;        /* prep de cada nivel: [w, h, primeiro, t, razao, raio] */
  if (np == 7 && x[5] == 0x3f000000u) return 5;        /* final: [W, H, WW, WH, escala, t, 0] */
  return -1;
}
static uint32_t *lp_emit_t(uint32_t *at, const struct lp_pass *p, uint32_t i, uint64_t table, uint64_t mk, uint32_t val, float t) {
  uint32_t x[8]; for (int j = 0; j < 8; j++) x[j] = g_lp->xpush[8 * i + j];
  int ts = lp_t_slot(p, i); if (ts >= 0) memcpy(&x[ts], &t, 4);
  return lp_emit(at, p, table, mk, val, x, (int)g_lp->kernels[p->k].npush);
}
static uint32_t lp_build_dbl(uint32_t *w, int k, uint32_t *ov) {
  uint64_t mk = g_va + g_lp->off_mark;
  uint32_t *at = w, v[4], val = 0x1000;
  if (!g_lp->xpush) return 0;
  uint32_t first_t = g_lp->npasses, last_net = 0;      /* rede: do 1o passe com t ate o ultimo com push fixo */
  for (uint32_t i = 0; i < g_lp->npasses; i++) { const struct lp_pass *p = &g_lp->passes[i];
    if (p->mode == 4) continue;
    if (lp_t_slot(p, i) >= 0 && i < first_t) first_t = i;
    if (p->cap == 2) last_net = i; }
  if (first_t >= g_lp->npasses || last_net < first_t) return 0;
  at = barrier(at, mk, val++);
  at = gpu_ts(at, mk + 0x200);
  at[0] = 0xc0065800u; at[1] = 0; at[2] = 0xffffffffu; at[3] = 0xffffffu; at[4] = 0; at[5] = 0; at[6] = 0xa; at[7] = (1u << 7) | (1u << 8) | (1u << 9); at += 8;
  v[0] = 0; v[1] = 0; v[2] = 0;                         at = sh(at, 0xb810, 3, v);
  v[0] = 0;                                             at = sh(at, 0xb854, 1, v);
  v[0] = 0;                                             at = sh(at, 0xb8a0, 1, v);
  v[0] = 0xffffffffu; v[1] = 0xffffffffu;               at = sh(at, 0xb858, 2, v);
  v[0] = 0; v[1] = 0;                                   at = sh(at, 0xb864, 2, v);
  v[0] = 0; v[1] = 0; v[2] = 0; v[3] = 0;               at = sh(at, 0xb890, 4, v);
  uint64_t save = mk + 0x100;
  if (g_lp->scr_wave) {
    at[0] = 0xc0044000u; at[1] = 0u | (5u << 8) | (1u << 20); at[2] = 0xb860u >> 2; at[3] = 0;
    at[4] = (uint32_t)save; at[5] = (uint32_t)(save >> 32); at += 6;
    v[0] = g_lp->scr_waves | ((g_lp->scr_wave >> 10) << 12); at = sh(at, 0xb860, 1, v);
  }
  uint32_t ovn = 0;
  for (int j = 0; j < 4; j++) ov[j] = 0;
  { int got_ov = 0, got_mn = 0;   /* (0019/0027) contador e menu no atual antes de tudo */
    for (uint32_t i = 0; i < g_lp->npasses; i++) { const struct lp_pass *p = &g_lp->passes[i];
      if (p->mode == 4 || p->ref[0] != -2) continue;
      int ovp = lp_is_ov(p), mn = !ovp && lp_is_menu(p);
      if ((!ovp || got_ov) && (!mn || got_mn)) continue;
      static const uint32_t z3[3] = {0, 0, 0};
      at = lp_emit(at, p, g_va + g_lp->off_tables + ((uint64_t)(k * LP_NVAR) * g_lp->npasses + i) * (uint64_t)g_lp->table_sz, mk, val++, z3, ovp ? 3 : (int)g_lp->kernels[p->k].npush);
      if (ovp) { got_ov = 1; ov[ovn++] = (uint32_t)(g_push_at - w); } else got_mn = 1;
    } }
  #define TBL(i)  (g_va + g_lp->off_tables + ((uint64_t)(k * LP_NVAR) * g_lp->npasses + (i)) * (uint64_t)g_lp->table_sz)
  #define TBL4(i) (g_va + MH_OFF_DBL_TABLES + ((uint64_t)k * g_lp->npasses + (i)) * (uint64_t)g_lp->table_sz)
  for (uint32_t i = 0; i < g_lp->npasses; i++) {
    const struct lp_pass *p = &g_lp->passes[i];
    if (p->mode == 4) continue;                          /* so contador+menu (lista "so o jogo") */
    if (lp_ov_skip(p)) continue;                         /* (0019) */
    if (p->mode == 8 && g_vg_stage >= 2) continue;
    if (p->mode == 9 && g_vg_stage < 2) continue;
    if (p->mode >= 5 && p->mode <= 7 && p->mode != 5) continue;
    if (p->cap == 1) continue;                            /* captura (diagnostico) */
    int npush = (int)g_lp->kernels[p->k].npush;
    if (p->push[0] == 0xEEEE0001u && lp_binds(p, -3)) continue;   /* Guard final: supoe t = 1/2 */
    if (p->cap == 2) {                                   /* rede e piramide */
      if (i < first_t) { at = lp_emit(at, p, TBL(i), mk, val++, g_lp->xpush + 8 * i, npush); continue; }
      at = lp_emit_t(at, p, i, TBL(i), mk, val++, 1.0f / 3.0f);
      if (i == last_net)                                 /* a rede inteira de novo, t = 2/3, saida no 4o buffer */
        for (uint32_t j = first_t; j <= last_net; j++) { const struct lp_pass *q = &g_lp->passes[j];
          if (q->mode == 4 || q->cap != 2) continue;
          at = lp_emit_t(at, q, j, lp_binds(q, -3) ? TBL4(j) : TBL(j), mk, val++, 2.0f / 3.0f); }
      continue;
    }
    uint32_t pext[6] = {2560, 1440, 0, 0, 0, 0};
    const uint32_t *pp = p->push;
    if (npush == 2) {
      for (int j = 0; j < 2; j++) { uint32_t x = p->push[j]; pext[j] = x == 0xEEEE0001u ? g_ext_w[0] : x == 0xEEEE0002u ? g_ext_h[0] : x; }
      if ((p->push[0] & 0xffff0000u) != 0xEEEE0000u) {
        pext[0] = p->push[0] ? p->push[0] : 2560; pext[1] = p->push[1] ? p->push[1] : 1440;
        if (p->ref[0] <= -20 && p->ref[0] >= -21 && !(p->push[0] & 0x80000000u)) { int e = -20 - p->ref[0]; if (g_ext_w[e]) { pext[0] = g_ext_w[e]; pext[1] = g_ext_h[e]; } }
      }
      pp = pext;
    } else if (npush != 6) { static const uint32_t z3[3] = {0, 0, 0}; pp = z3; }
    for (int copy = 0; copy < (lp_binds(p, -3) ? 2 : 1); copy++) {   /* HUD/menu do quadro gerado: nos dois */
      at = lp_emit(at, p, copy ? TBL4(i) : TBL(i), mk, val++, pp, npush);
      if (npush == 3 && ovn < 4) ov[ovn++] = (uint32_t)(g_push_at - w);
    }
  }
  #undef TBL
  #undef TBL4
  at = gpu_ts(at, mk + 0x210);
  if (g_lp->scr_wave) { at[0] = 0xc0035f00u; at[1] = (uint32_t)save; at[2] = (uint32_t)(save >> 32); at[3] = (0xb860u - 0xb000u) >> 2; at[4] = 1; at += 5; }
  return (uint32_t)(at - w);
}
/* monta e envia as tabelas com o 4o buffer e as 2 listas duplas; publica no estado (0 se nao ha 4o buffer) */
static int upload(pid_t pid, uint64_t va, const void *src, uint64_t len, FILE *f, const char *what);
static int lp_dbl_setup(pid_t pid, FILE *f, struct mh_state *s) {
  s->dbl_words[0] = s->dbl_words[1] = 0; memset(s->dbl_ov, 0, sizeof s->dbl_ov);
  if (!g_gen2 || !g_lp->xpush) return 0;
  uint64_t tb = 2ULL * g_lp->npasses * g_lp->table_sz;
  if (MH_OFF_DBL_TABLES + tb > g_lp->off_images || MH_OFF_DBL < g_lp->off_ui + 4096 + FONT_LEN) { fprintf(f, "quadro extra: sem espaco na alocacao\n"); return 0; }
  uint8_t *tables = calloc(1, tb), *streams = calloc(1, 2 * MH_DBL_SLOT);
  if (!tables || !streams) { free(tables); free(streams); return 0; }
  g_dbl_tbl = 1;
  for (int k = 0; k < 2; k++) for (uint32_t p = 0; p < g_lp->npasses; p++)
    lp_build_table((uint32_t *)(tables + ((uint64_t)k * g_lp->npasses + p) * g_lp->table_sz), &g_lp->passes[p], k);
  g_dbl_tbl = 0;
  uint32_t wds[2];
  for (int k = 0; k < 2; k++) wds[k] = lp_build_dbl((uint32_t *)(streams + k * MH_DBL_SLOT), k, s->dbl_ov[k]);
  int ok = wds[0] && wds[1] && wds[0] * 4 <= MH_DBL_SLOT && wds[1] * 4 <= MH_DBL_SLOT &&
           upload(pid, g_va + MH_OFF_DBL_TABLES, tables, tb, f, "tabelas4") == 0 &&
           upload(pid, g_va + MH_OFF_DBL, streams, 2 * MH_DBL_SLOT, f, "duplas") == 0;
  free(tables); free(streams);
  fprintf(f, "quadro extra: listas duplas %u %u palavras ok=%d\n", wds[0], wds[1], ok);
  if (!ok) return 0;
  s->dbl_words[0] = wds[0]; s->dbl_words[1] = wds[1]; s->off_dbl = MH_OFF_DBL;
  return 1;
}
