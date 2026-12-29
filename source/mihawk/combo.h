/* Copyright (C) 2026 LPZ — SPDX-License-Identifier: GPL-3.0-or-later */
/* XRS COMBO (LPZ 2.x): engine XRS + "Optical flow = Lossless". The Lossless (LSFG) chain from the player's own
 * /data/lpz/lossless.pack generates the in-between frame on the whole screen (straight into the XRS generated
 * frame, ref -4); a mask (xrs/combo/cb_*.comp, spec fg_viagem/fluxo/combo_spec.py) gives a per-pixel weight w
 * (960x540) and vg_sync_gmont writes mix(L, G, w) - the XRS result only where it is better (character, own car,
 * HUD, static areas, ghosts). No Lossless code is shipped: kernels, images and passes come from the pack at run time.
 *
 * EXL = EX (the XRS pipe, untouched) + the LSFG passes + the combo passes, built in RAM. Only used while the combo
 * is on (lsfg_upload picks it); with the combo off the XRS runs EX exactly as before (gmont: EXT 103 = 0).
 *  - real list (mode 2), after the XRS real passes: 28 boxcopy that shift the 3 history slots of the alpha outputs
 *    (oldest <- previous <- newest; the mid list is built once per k, so the history variant h is always 0), then the
 *    29 LSFG real-frame passes (mipmaps + alpha; alpha writes the newest slot).
 *  - mid list (mode 10), after rg_lab and before vg_sync_gdec: the 71 LSFG generated-frame passes (beta, gamma, delta,
 *    generate -> -4), cb_in, cb_a, 8 x cb_m (-> w); after vg_sync_decb: cb_dmw (w into DM.z); then gmont mixes.
 *  - memory (offsets from off_images), all inside dead space of EX (94 MiB total unchanged):
 *      history of the alpha outputs (persistent): images 1+2 (counter/menu saves, unused by XRS), then the hole
 *      0x45b0000, the rest of IDXB, the tail;
 *      every temporary (LSFG real + mid, mask): DA+DB+rest of IDXA 0x1690000..0x24e0000, lifetime heap; that area is
 *      only written by vg_sync_gdec (mid, after all of them) and read by gmont;
 *      tables of EXL, the extra code (combo kernels + the pack's code) and w: the rest of KEY 0x1000000..0x1650000.
 * Refused (clear log line + menu reason) when the pack does not match: never crashes the game. */
#pragma once
#include "../lsfg/combo_k.h"
#define CB_EXT 103            /* EXT word: 1.0 only while EXL runs (gmont mixes) */
#define CB_LBAR 0x4C424152u   /* light barrier between our mid passes (lp_build_mid) */
struct cb_rg { uint32_t a, b; };
static const struct cb_rg CB_PERS[] = {{0x10000, 0x7c0000}, {0x45b0000, 0x4670000}, {0x30f0000, 0x3370000}, {0x5b10000, 0x5c00000}};
static const struct cb_rg CB_SCR = {0x1690000, 0x24e0000};
static const struct cb_rg CB_FIX = {0x1000000, 0x1650000};
/* area written only by the diagnostic capture (images 15-21) and image 22 (unused): free for temporaries of any lifetime (a
 * capture taken with the combo on would come out mixed with Lossless data). NOT images 8-11: the copy of the game's vectors
 * (sub.c, 53g) lives there - TEST77 put two mask images on it and corrupted the vectors the XRS read after the mask. */
static const struct cb_rg CB_CAP[1] = {{0x4670000, 0x4cb0000}};
static struct lp_kernel *g_xk; static struct lp_image *g_xi; static struct lp_pass *g_xp; static unsigned char *g_xcon, *g_xcode;
static uint32_t g_xcode_len, g_xcode_off, *g_xhi, g_xnhi;
static int g_combo_ok, g_combo_built;   /* EXL ready; build tried */
static int g_combo_want, g_combo_block, g_combo_act, g_combo_t0 = -1, g_combo_crash;   /* g_combo_crash: (80) blocked because the last session with this same ELF crashed */
#ifdef LPZ_TEST_CODE   /* (80) written in the guard file: a guard left by another build is ignored */
#define CB_BUILD_ID LPZ_VERSION " " LPZ_TEST_CODE " " __DATE__ " " __TIME__
#else
#define CB_BUILD_ID LPZ_VERSION " " __DATE__ " " __TIME__
#endif
//   /* tune "fluxo 9" (menu Lossless) or "combo 1"; refused until restart; EXL running; 15 s guard */
#define CB_GUARD "/data/lpz/combo_em_teste"   /* exists while a combo session has not run 15 s: found at start = the last one crashed */
static char g_combo_why[120];
static char g_combo_map[400];  /* memory placement (log) */
static uint32_t g_cb_npl, g_cb_nmid, g_cb_nimg, g_cb_zb;

/* (TEST79) combo capture: 8 images 480x270 rgba8 (pitch 512) kept apart (persistent area), written by cb_cp only on the
 * requested frame (EXT 104 != EXT 105); 8 copies + 1 disarm pass in the mid list (they exit at once on the other frames). */
#define CB_CAPI {0, 0x90000, 512, 270, 56, 0}
#define CB_NCAPP 10
#define CB_NCAP 9   /* (TEST80) + w_fim: o w de novo no fim da lista (se mudou, alguem pisa nele depois do cb_f2) */
#define CB_EXT_CAPREQ 104
#define CB_EXT_CAPDONE 105
static const char *const CB_CAPN[CB_NCAP] = {"n", "n1", "l", "v", "z", "w", "h_gmont", "h_final", "w_fim"};   /* v: V xy 16 bits (v*32+32768); z: float bits */
static int16_t g_cb_capimg[CB_NCAP]; static int16_t g_cb_hold = -1;   /* g_cb_hold: (TEST80) hold image of the character (zeroed on upload) */
static int cb_fail(const char *m) { snprintf(g_combo_why, sizeof g_combo_why, "%s", m); g_combo_ok = 0; return 0; }
static int cb_ov(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return a < d && c < b; }
/* Builds EXL from EX + LG50. Returns 1 when ready; otherwise g_combo_why says why. */
/* (RC12) the flow generator inside the combo: 0 = Lossless (the player's pack), 1 = MihawkGen (GPL network, github.com/mihawk-99/PS5_MihawkGen,
 * the same MG pipe as "MihawkGen + Guard": pyramid + network + final_C, written where Lossless writes (-4); rcas and its Guard left out) */
static int g_cb_var, g_cb_var_want;
/* (RC12) "Lossless + Guard" inside XRS Sync: the Guard section of the MG pipe (vg_clear, vg_ext, vg_maska/b/c, vg_guard: the same passes,
 * bindings and kernels as the standalone engines; the Guard kernel is the current one of guard_k.h, with lsg_hud) runs right after
 * the flow chain, on the frame the flow wrote (-4). Previous depth = -26 (the copy XRS already keeps). tune combo_guard, default 3 since RC13 (0 off, 1 full, 2 character, 3 head band)
 * (off = the combo exactly as RC11 with combo_m 0 + combo_hud 1); changing it live rebuilds the combo (off, build, on). */
static int g_cb_guard, g_cb_guard_want;
static int cb_guard_tune(void) { float v = tune_num("combo_guard", 3.0f); return v >= 2.5f ? 3 : v >= 1.5f ? 2 : v >= 0.5f ? 1 : 0; }   /* 0 off, 1 Guard, 2 only on the character, 3 only the head band of the character (RC13 default) */
static int cb_other(void) { return g_combo_built && (g_cb_var != g_cb_var_want || (g_cb_var < 2 && g_cb_guard != cb_guard_tune())); }   /* (RC14) sync: the full Guard, combo_guard does not apply */   /* built EXL is not the one asked */
#ifdef CB_HOST
static uint32_t *g_cb_xp; static uint8_t *g_cb_xpo; static int g_cb_gp0;   /* MihawkGen passes: 8 fixed push constants per EXL pass (lp_build_mid) */
#endif   /* (declared in lsfg_build.h in the injector) */
#include "syncmg.h"   /* (RC14) MihawkGen in XRS Sync timing (g_cb_var 2) */
static int cb_build(void) {
  g_combo_built = 1; g_combo_ok = 0; EXL.npasses = 0;
  g_sy_hist = 0; g_sy_stk = 0;   /* (RC24b, RC25) */
  if (g_cb_var_want == 2) { g_cb_guard_want = 0; return sy_build(); }
  if (g_cb_var_want == 3) { g_cb_guard_want = 0; return sy_build_lsl(); }   /* (RC15) Lossless in XRS Sync timing */
  free(g_cb_xp); free(g_cb_xpo); g_cb_xp = 0; g_cb_xpo = 0;
  const int mg = g_cb_var_want == 1; g_cb_var = g_cb_var_want;
  g_cb_guard_want = cb_guard_tune(); g_cb_guard = g_cb_guard_want;   /* (RC12) applies at the next build (open or generator switch) */
  free(g_xk); free(g_xi); free(g_xp); free(g_xcon); free(g_xcode); free(g_xhi); g_xk = 0; g_xi = 0; g_xp = 0; g_xcon = 0; g_xcode = 0; g_xhi = 0;
  const struct lp_pipe *L = mg ? &MG : &LG50, *X = &EXI;   /* (TEST81) EX + the world-icon pass (or EX itself if ic_build failed) */
  if (g_ex_src != &EX) return cb_fail("combo only at 4K output (RC2)");   /* (RC2) its masks, history copies and staging areas were made for the 4K pipe */
  if (mg) { if (!L->npasses || !L->xpush || !L->init || L->nimages < 31 || L->images[30].w != 3840 || L->images[30].h != 2160) return cb_fail("MihawkGen pipe not the 4K one"); }
  else {
  if (!L->npasses) return cb_fail("no lossless.pack");
  if (L->flow_w != 1920 || L->flow_h != 1080) return cb_fail("pack is not the 4K 50% flow one (make it again with LPZ Lossless Builder)"); }
  if (L->consts_len > 0x800 || X->consts_len < 0x800) return cb_fail("pack constants do not fit");
  /* XRS pipe layout this combo was made for (memory map, see the header) */
  if (X->nimages != 79 || X->off_images != 0x200000 || X->total != 0x5e00000 || X->table_sz != 768 || X->nkernels < EX_KW_N || X->nkernels > EX_KW_N + 3)
    return cb_fail("XRS pipe changed: combo layout not valid");
  for (uint32_t i = 0; i < X->nimages; i++) { const struct lp_image *m = &X->images[i];
    if (!m->size || i == 1 || i == 2 || i == 3 || i == 4 || i == 5) continue;   /* hosts whose dead parts are used */
    for (unsigned r = 0; r < sizeof CB_PERS / sizeof CB_PERS[0]; r++) if (cb_ov(m->off, m->off + m->size, CB_PERS[r].a, CB_PERS[r].b)) return cb_fail("XRS pipe changed: dead space taken");
    if (cb_ov(m->off, m->off + m->size, CB_FIX.a, CB_FIX.b)) return cb_fail("XRS pipe changed: dead space taken (KEY)");
    if (i != 62 && i != 63 && cb_ov(m->off, m->off + m->size, CB_SCR.a, CB_SCR.b)) return cb_fail("XRS pipe changed: dead space taken (DA)");
    int capi = i >= 15 && i <= 22;
    for (int r = 0; r < 1; r++) if (!capi && cb_ov(m->off, m->off + m->size, CB_CAP[r].a, CB_CAP[r].b)) return cb_fail("XRS pipe changed: dead space taken (capture)"); }
  for (uint32_t i = 15; i <= 22; i++) if (X->images[i].size) {   /* those must be used by the capture only */
    for (uint32_t q = 0; q < X->npasses; q++) for (int j = 0; j < X->passes[q].nbind; j++)
      if (X->passes[q].ref[j] == (int)i && X->passes[q].type[j] != 'P' && X->passes[q].type[j] != 'U' && !X->passes[q].cap) return cb_fail("XRS pipe changed: capture area in use"); }
  for (uint32_t i = 0; i < X->npasses; i++) for (int j = 0; j < X->passes[i].nbind; j++)
    if (X->passes[i].type[j] == 'U' && X->passes[i].ref[j] > -1000) return cb_fail("XRS pipe uses the LSFG constants");
  /* XRS anchors: first mid pass, vg_sync_gdec, vg_sync_gmont (bindings), boxcopy kernel */
  int i0 = -1, igd = -1, igm = -1, kbox = -1;
  for (uint32_t i = 0; i < X->npasses; i++) { const struct lp_pass *p = &X->passes[i];
    if (p->mode == 10 && i0 < 0) i0 = (int)i;
    if (p->mode == 10 && p->nbind == 16 && !memcmp(p->type, "PTTTTTBBITTTBBBI", 16) && igd < 0) igd = (int)i;
    if (p->mode == 10 && p->nbind == 16 && !memcmp(p->type, "PTTTTTBBITTTBBBT", 16) && p->ref[8] == -4 && igm < 0) igm = (int)i;   /* (TEST81) the first: EXI has gmont full + gmont lean */
    if (X->kernels[p->k].npush == 6 && p->nbind == 2 && p->type[0] == 'I' && p->type[1] == 'I' && kbox < 0) kbox = p->k; }
  if (i0 < 0 || igd < i0 || igm < igd || kbox < 0) return cb_fail("XRS pipe changed: mid passes not found");
  for (int i = i0; i < (int)X->npasses; i++) if (X->passes[i].mode == 2 && i < igm) return cb_fail("XRS pipe changed: real pass inside the mid list");
  const int16_t r_ext = X->passes[igm].ref[6], r_rg = X->passes[igm].ref[12], r_dm = X->passes[igm].ref[15];
  enum { MAXLP = 200, MAXLV = 8 };
  int keep[MAXLP], nk = 0, nreal = -1, runs = 0; int16_t outs[3][MAXLV][8]; int nout[MAXLV] = {0};
  int16_t r_flow = -1; int mg_out = -1;
  if (mg) {   /* (RC12) MihawkGen: every network pass (cap 2: down, pool, prep, conv, update) up to final_C; final_C writes -4 */
    int fc = -1;
    for (uint32_t i = 0; i < L->npasses && fc < 0; i++) { const struct lp_pass *p = &L->passes[i];
      if (p->cap == 2 && L->kernels[p->k].npush == 7 && p->nbind == 6 && !memcmp(p->type, "SSSSIS", 6) && p->ref[0] == -1 && p->ref[1] == -2) fc = (int)i; }
    if (fc < 0) return cb_fail("MihawkGen pipe: final pass not found");
    mg_out = L->passes[fc].ref[4];
    if (mg_out < 0 || (uint32_t)mg_out >= L->nimages || L->images[mg_out].w != 3840) return cb_fail("MihawkGen pipe: output not 4K");
    for (int i = 0; i <= fc; i++) { const struct lp_pass *p = &L->passes[i];
      if (p->cap != 2 || p->mode != 2) continue;
      if (p->k >= L->nkernels || p->nbind > 16) return cb_fail("MihawkGen pipe: bad pass");
      for (int j = 0; j < p->nbind; j++) if (p->ref[j] < 0 && p->ref[j] != -1 && p->ref[j] != -2) return cb_fail("MihawkGen pipe: unexpected binding");
      if (nk >= MAXLP) return cb_fail("MihawkGen pipe: too many passes");
      keep[nk++] = i; }
    nreal = nk;
  } else {
  /* ---- the LSFG chain in the pack (order of mklsfg.py): P0 = mipmaps of the current frame ... generate -> 3rd buffer */
  int s = -1, g = -1;
  for (uint32_t i = 0; i < L->npasses && s < 0; i++) { const struct lp_pass *p = &L->passes[i];
    if (p->nbind >= 5 && p->type[0] == 'U' && p->type[1] == 'P' && p->type[2] == 'T' && p->ref[2] == -2) { int ok = 1; for (int j = 3; j < p->nbind; j++) ok &= p->type[j] == 'I'; if (ok) s = (int)i; } }
  if (s < 0) return cb_fail("pack: Lossless chain not found (mipmaps)");
  for (uint32_t i = (uint32_t)s + 1; i < L->npasses && g < 0; i++) { const struct lp_pass *p = &L->passes[i];
    if (p->nbind == 9 && !memcmp(p->type, "UPPTTTTTI", 9) && p->ref[3] == -1 && p->ref[4] == -2 && p->ref[8] == -3) g = (int)i; }
  if (g < 0) return cb_fail("pack: Lossless chain not found (generate)");
  /* walk: drop history variants 6/7 and the boxcopy ("previous frame clean"); the real part ends after the 7th run of
   * variants 5,6,7 (alpha stage 3 per level); the next runs are beta/gamma/delta */
  for (int i = s; i <= g; i++) { const struct lp_pass *p = &L->passes[i];
    if (p->k >= L->nkernels || p->nbind > 16) return cb_fail("pack: bad pass");
    if (L->kernels[p->k].npush == 6 && p->nbind == 2) continue;                    /* boxcopy */
    if (p->mode != 2 && p->mode != 5 && p->mode != 6 && p->mode != 7) return cb_fail("pack: unexpected pass mode");
    if (p->mode == 5 && nreal < 0) {                                                  /* a run of 3 variants */
      if (i + 2 > g || L->passes[i + 1].mode != 6 || L->passes[i + 2].mode != 7) return cb_fail("pack: history variants out of order");
      if (runs < 7) { int no = 0;
        for (int h = 0; h < 3; h++) { const struct lp_pass *q = &L->passes[i + h]; int n = 0;
          for (int j = 0; j < q->nbind; j++) if (q->type[j] == 'I') { if (n >= 8) return cb_fail("pack: too many alpha outputs"); outs[h][runs][n++] = q->ref[j]; }
          if (h && n != no) return cb_fail("pack: alpha outputs differ");
          no = n; }
        nout[runs] = no; }
      runs++;
    }
    if (p->mode == 6 || p->mode == 7) continue;
    if (nk >= MAXLP) return cb_fail("pack: too many passes");
    keep[nk++] = i;
    if (p->mode == 5 && runs == 7 && nreal < 0) nreal = nk;                          /* after the last alpha stage-3 pass */
  }
  if (nreal != 29 || nk - nreal != 71) { snprintf(g_combo_why, sizeof g_combo_why, "pack: chain is %d + %d passes, expected 29 + 71", nreal, nreal < 0 ? nk : nk - nreal); return 0; }
  r_flow = L->passes[g].ref[5];                                        /* gamma[-1].out: the Lossless flow (mask input) */
  if (!mg && (r_flow < 0 || (uint32_t)r_flow >= L->nimages || L->images[r_flow].fmt != 71 || L->images[r_flow].w != 480 || L->images[r_flow].h != 270)) return cb_fail("pack: flow image not 480x270 rgba16f");
  }
  /* images and kernels used by the chain */
  static int16_t imap[4096]; static int16_t kmap[256]; static uint8_t pers[4096];
  for (uint32_t i = 0; i < L->nimages && i < 4096; i++) { imap[i] = -1; pers[i] = 0; }
  for (int i = 0; i < 256; i++) kmap[i] = -1;
  if (L->nimages > 4096) return cb_fail("pack: too many images");
  for (int r = 0; r < 7; r++) for (int h = 0; h < 3; h++) for (int c = 0; c < nout[r]; c++) { int m = outs[h][r][c]; if (m < 0 || (uint32_t)m >= L->nimages) return cb_fail("pack: bad alpha image"); pers[m] = 1; }
  if (mg) { if (L->init_img < 0 || (uint32_t)L->init_img >= L->nimages) return cb_fail("MihawkGen pipe: no weights image"); pers[L->init_img] = 1; }   /* the network weights: uploaded once, kept */
  uint32_t nli = 0, nlk = 0, scr_need = 0, npsbc = 0;
  for (int t = 0; t < nk; t++) { const struct lp_pass *p = &L->passes[keep[t]];
    const struct lp_kernel *kk = &L->kernels[p->k];
    if (kk->scratch > scr_need) scr_need = kk->scratch;              /* psbc kernels are fine: lp_build_table already writes their table layout */
    if (kk->psbc && kmap[p->k] < 0) npsbc++;
    if (kmap[p->k] < 0) kmap[p->k] = (int16_t)(X->nkernels + CB_NK + nlk++);
    for (int j = 0; j < p->nbind; j++) { int m = p->ref[j]; char ty = p->type[j];
      if (ty == 'U' || ty == 'P' || m < 0) continue;
      if ((uint32_t)m >= L->nimages) return cb_fail("pack: bad image ref");
      if (m == L->null_img || m == mg_out) continue;                                  /* 1x1 black: EX image 0; MihawkGen output: -4 */
      if (imap[m] < 0) imap[m] = (int16_t)(X->nimages + nli++); } }
  for (int r = 0; r < 7; r++) for (int h = 0; h < 3; h++) for (int c = 0; c < nout[r]; c++) if (imap[outs[h][r][c]] < 0) imap[outs[h][r][c]] = (int16_t)(X->nimages + nli++);
  if (X->nkernels + CB_NK + nlk > 255) return cb_fail("too many kernels");
  if (scr_need && (!L->scr_waves || L->scr_wave < scr_need)) return cb_fail("pack: kernel spill without scratch settings");
  /* combo images (after the LSFG ones) */
  enum { CI_N, CI_N1, CI_L, CI_VC, CI_Z, CI_H, CI_M0, CI_P, CI_W, CI_ZB, CI_HOLD, CI_C0, CI_C8 = CI_C0 + 8, CI_NUM };   /* C0..C8: combo capture (TEST79/80); HOLD: character hold (TEST80) */
  static const struct lp_image CIM[CI_NUM] = {
    {0, 0x200000, 960, 540, 56, 0}, {0, 0x200000, 960, 540, 56, 0}, {0, 0x200000, 960, 540, 56, 0},   /* N, N1, L: rgba8 linear */
    {0, 0x400000, 960, 540, 71, 0}, {0, 0x200000, 960, 540, 22, 0}, {0, 0xc0000, 960, 540, 1, 27},     /* VC rgba16f, Z r32f, hud r8 */
    {0, 0x400000, 960, 540, 71, 0}, {0, 0xc0000, 960, 540, 1, 27},                                     /* M0 rgba16f, P r8 (bits da morfologia) */
    {0, 0xc0000, 960, 540, 1, 27}, {0, 0x10000, 4108, 1, 22, 0},                                       /* W r8; ZB: histograma do Z + zmed (persistente) */
    {0, 0xc0000, 960, 540, 1, 27},                                                                     /* HOLD r8 (persistente) */
    CB_CAPI, CB_CAPI, CB_CAPI, CB_CAPI, CB_CAPI, CB_CAPI, CB_CAPI, CB_CAPI, CB_CAPI };                           /* capture: 480x270 used, rgba8 linear, pitch 512 */
  /* (RC12) the Guard section of the MG pipe: the 5 passes before its vg_guard */
  const struct lp_pipe *GP = &MG; int gq = -1, ngp = 0;
  if (g_cb_guard_want) { for (uint32_t i = 0; i < GP->npasses; i++) { const struct lp_pass *p = &GP->passes[i];
      if (p->nbind == 11 && p->type[9] == 'I' && p->ref[9] == -3 && p->ref[10] == -11 && p->ref[6] == -22) { gq = (int)i; break; } }
    static const char *const GT[6] = {"BBB", "TTTTB", "PTTTBB", "B", "B", "PTTTTTTBBIB"};
    if (gq < 5) return cb_fail("Guard section not found");
    for (int j = 0; j < 6; j++) { const struct lp_pass *p = &GP->passes[gq - 5 + j]; if (p->nbind != strlen(GT[j]) || memcmp(p->type, GT[j], p->nbind)) return cb_fail("Guard section changed"); }
    if (((GP->kernels[GP->passes[gq].k].rsrc2 >> 1) & 31) != ((GDK_R2 >> 1) & 31) || GP->kernels[GP->passes[gq].k].npush != 2) return cb_fail("Guard kernel layout changed");
    ngp = 6; }
  g_cb_guard = ngp > 0 ? g_cb_guard_want : 0;
  static const int16_t GIM[3] = {31, 33, 34};   /* MG images of the Guard section: EXT, row buffer, 8x8 block mask */
  uint32_t ni = X->nimages + nli + CI_NUM + (ngp ? 3 : 0), cbi = X->nimages + nli, gbi = X->nimages + nli + CI_NUM;
  #define CI(x) ((int16_t)(cbi + (x)))
  uint32_t ncopy = 0; for (int r = 0; r < 7; r++) ncopy += 2 * (uint32_t)nout[r];
  uint32_t np = X->npasses + ncopy + (uint32_t)nk + 7 + CB_NCAPP + (uint32_t)ngp;
  const uint32_t gk0 = X->nkernels + CB_NK + nlk;   /* (RC12) the 6 Guard-section kernels after the chain's */
  if (gk0 + (uint32_t)ngp > 255) return cb_fail("too many kernels");
  g_xk = calloc(gk0 + (uint32_t)ngp, sizeof *g_xk); g_xi = calloc(ni, sizeof *g_xi); g_xp = calloc(np, sizeof *g_xp);
  g_xcon = malloc(X->consts_len);
  if (mg) { g_cb_xp = calloc((size_t)np * 8, 4); g_cb_xpo = calloc(np, 1); if (!g_cb_xp || !g_cb_xpo) return cb_fail("out of memory"); }
  if (!g_xk || !g_xi || !g_xp || !g_xcon) return cb_fail("out of memory");
  memcpy(g_xcon, X->consts, X->consts_len); memcpy(g_xcon, L->consts, L->consts_len);   /* LSFG constants in the first 0x800 bytes (unused by XRS) */
  /* images */
  memcpy(g_xi, X->images, X->nimages * sizeof *g_xi);
  g_xi[3].size = 0x40000; g_xi[4].size = 0x40000; g_xi[5].size = 0;                  /* KEY/IDXA/IDXB: only their heads are used (dependency tracker) */
  for (uint32_t i = 0; i < L->nimages; i++) if (imap[i] >= 0) { g_xi[imap[i]] = L->images[i]; g_xi[imap[i]].off = 0xffffffffu; }
  for (int c = 0; c < CI_NUM; c++) { g_xi[cbi + c] = CIM[c]; g_xi[cbi + c].off = 0xffffffffu; }
  for (int c = 0; ngp && c < 3; c++) { if (GIM[c] >= (int)GP->nimages) return cb_fail("Guard images changed"); g_xi[gbi + c] = GP->images[GIM[c]]; g_xi[gbi + c].off = 0xffffffffu; }
  for (int j = 0; j < ngp; j++) g_xk[gk0 + j] = GP->kernels[GP->passes[gq - 5 + j].k];   /* offsets fixed with the code below */
  /* kernels: EX, combo, LSFG (code offsets fixed below) */
  memcpy(g_xk, X->kernels, X->nkernels * sizeof *g_xk);
  for (int c = 0; c < CB_NK; c++) g_xk[X->nkernels + c] = CB_KERNELS[c];
  for (uint32_t k = 0; k < L->nkernels; k++) if (kmap[k] >= 0) g_xk[kmap[k]] = L->kernels[k];
  /* passes */
  uint32_t n = 0;
  #define PADD(pp) (g_xp[n++] = (pp))
  for (int i = 0; i < i0; i++) PADD(X->passes[i]);
  /* (TEST79) the whole Lossless chain runs in the MID list. The mid list of the pair (N, N+1) runs BEFORE the real list of N+1
   * (blob: real flip, mid list, real list), so in TEST76-78 the alpha/mipmaps of the real list were one frame old: L was made
   * from the frames N, N+1 with the motion of (N-1, N) - rollback on camera turns and NPC judder. Now copies + alpha of N+1 run
   * first in the mid list, exactly the order of Lossless + Guard (one list per new frame: rotate, alpha of the new frame, generate). */
  g_cb_lb0 = g_cb_lb1 = 0;
  for (int i = i0; i < igd; i++) PADD(X->passes[i]);                                    /* XRS mid passes up to rg_lab (the gate first) */
  for (int pass = 0; pass < 2; pass++) for (int r = 0; r < 7; r++) for (int c = 0; c < nout[r]; c++) {   /* oldest <- previous, then previous <- newest */
    int ld = outs[pass ? 2 : 1][r][c], rd = 0;                                          /* (TEST78) slot nobody reads (e.g. the oldest of some levels): no copy */
    for (int t = 0; t < nk && !rd; t++) { const struct lp_pass *pp = &L->passes[keep[t]]; for (int j = 0; j < pp->nbind; j++) if (pp->ref[j] == ld && pp->type[j] == 'T') rd = 1; }
    if (!rd) { ncopy--; continue; }
    struct lp_pass q; memset(&q, 0, sizeof q); int src = imap[outs[pass ? 0 : 2][r][c]], dst = imap[ld];
    q.k = (uint8_t)kbox; q.mode = 10; q.nbind = 2; q.type[0] = 'I'; q.type[1] = 'I'; q.ref[0] = (int16_t)src; q.ref[1] = (int16_t)dst;
    q.push[4] = g_xi[src].w; q.push[5] = g_xi[src].h; q.gx = (uint16_t)((g_xi[src].w + 7) / 8); q.gy = (uint16_t)((g_xi[src].h + 7) / 8);
    PADD(q); }
  int first_lsfg_real = (int)n;
  for (int t = 0; t < nk; t++) {
    struct lp_pass q = L->passes[keep[t]];
    q.k = (uint8_t)kmap[q.k]; q.mode = 10; q.cap = 0;
    for (int j = 0; j < q.nbind; j++) { char ty = q.type[j]; int m = q.ref[j];
      if (ty == 'U' || ty == 'P') continue;
      if (m == -3 || (mg && m == mg_out)) q.ref[j] = -4;                              /* generate -> the XRS generated frame */
      else if (m >= 0) q.ref[j] = m == L->null_img ? 0 : imap[m]; }
    if (g_xk[q.k].npush < 6) q.push[5] = CB_LBAR;   /* the pack's own push constants stay (as in Lossless + Guard) */
    if (mg) { memcpy(g_cb_xp + 8 * n, L->xpush + 8 * keep[t], 32); g_cb_xpo[n] = 1; q.cap = 0; }   /* MihawkGen: its fixed push constants (t = 1/2) */
    PADD(q); }
  (void)first_lsfg_real;
  g_cb_gp0 = ngp ? (int)n : -1;
  for (int j = 0; j < ngp; j++) {   /* (RC12) Guard section on the flow frame */
    struct lp_pass q = GP->passes[gq - 5 + j]; q.k = (uint8_t)(gk0 + j); q.mode = 10; q.cap = 0;
    for (int b = 0; b < q.nbind; b++) { char ty = q.type[b]; int m = q.ref[b]; if (ty == 'U' || ty == 'P') continue;
      if (m == -3) q.ref[b] = -4; else if (m == 32) q.ref[b] = -26;   /* previous depth: XRS's own copy */
      else if (m >= 0) { int c = 0; while (c < 3 && GIM[c] != m) c++; if (c == 3) return cb_fail("Guard section: unexpected image"); q.ref[b] = (int16_t)(gbi + c); } }
    PADD(q); }
  const struct { int k; char t[16]; int16_t r[16]; } CP[] = {
    {CBK_IN, "TTTTTTBBIIIIII", {-1, -2, -4, -20, -21, -22, r_ext, r_rg, CI(CI_N), CI(CI_N1), CI(CI_L), CI(CI_VC), CI(CI_Z), CI(CI_H)}},
    {CBK_A, "PTTTTTTIBBT", {2, CI(CI_N), CI(CI_N1), CI(CI_L), CI(CI_VC), CI(CI_Z), r_flow >= 0 ? imap[r_flow] : (int16_t)0, CI(CI_M0), CI(CI_ZB), r_ext, CI(CI_HOLD)}},   /* (RC11) + hold of the previous frame (hysteresis) */   /* (TEST80) + EXT (106: flags) */
    {CBK_ZH, "TTB", {CI(CI_VC), CI(CI_Z), CI(CI_ZB)}}, {CBK_ZM, "B", {CI(CI_ZB)}},
    {CBK_F1, "TTIIB", {CI(CI_M0), CI(CI_H), CI(CI_P), CI(CI_HOLD), r_ext}}, {CBK_F2, "TIB", {CI(CI_P), CI(CI_W), r_ext}},   /* (RC9) + EXT: counters of the XRS parts (222..227) */
    {CBK_DMW, "TI", {CI(CI_W), r_dm}} };
  /* order: cb_in, cb_zh, cb_zm, cb_a (reads ZB), cb_f1, cb_f2 -> w */
  static const int CORD[7] = {0, 2, 3, 1, 4, 5, 6};
  #define CAPP(src, ci, md, gx_) do { struct lp_pass cq; memset(&cq, 0, sizeof cq); cq.k = (uint8_t)(X->nkernels + CBK_CP); cq.mode = 10; cq.nbind = 3; memcpy(cq.type, "BTI", 3); \
    cq.ref[0] = r_ext; cq.ref[1] = (int16_t)(src); cq.ref[2] = CI(ci); cq.gx = (gx_); cq.gy = (gx_) == 1 ? 1 : 34; cq.push[0] = (md); cq.push[1] = 1; cq.push[5] = CB_LBAR; PADD(cq); } while (0)
  for (int cc = 0; cc < 7; cc++) { int c = CORD[cc];
    struct lp_pass q; memset(&q, 0, sizeof q);
    q.k = (uint8_t)(X->nkernels + CP[c].k); q.mode = 10; q.nbind = (uint8_t)strlen(CP[c].t); memcpy(q.type, CP[c].t, q.nbind);
    for (int j = 0; j < q.nbind; j++) q.ref[j] = CP[c].r[j];
    q.gx = 120; q.gy = 68; q.push[0] = 0xEEEE0001u; q.push[1] = 0xEEEE0002u; q.push[5] = CB_LBAR;
    if (CP[c].k == CBK_ZH) { q.gx = 48; q.gy = 38; } else if (CP[c].k == CBK_ZM) { q.gx = 1; q.gy = 1; }
    else if (CP[c].k == CBK_F1 || CP[c].k == CBK_F2) { q.gx = 60; q.gy = 34; }   /* 16x16 tiles */
    if (c == 6) { for (int i = igd; i < igm; i++) PADD(X->passes[i]); }               /* gdec, decb, then w into DM.z */
    PADD(q);
    if (c == 0) { CAPP(CI(CI_N), CI_C0 + 0, 1, 60); CAPP(CI(CI_N1), CI_C0 + 1, 1, 60); CAPP(CI(CI_L), CI_C0 + 2, 1, 60); CAPP(CI(CI_VC), CI_C0 + 3, 3, 60); CAPP(CI(CI_Z), CI_C0 + 4, 4, 60); }
    if (c == 5) CAPP(CI(CI_W), CI_C0 + 5, 2, 60); }
  int igd_x = -1; for (uint32_t i = 0; i < n; i++) if (g_xp[i].mode == 10 && g_xp[i].nbind == 16 && !memcmp(g_xp[i].type, "PTTTTTBBITTTBBBI", 16)) { igd_x = (int)i; break; }
  PADD(X->passes[igm]); uint32_t ia = (uint32_t)igm + 1;
  if (ia < X->npasses && X->passes[ia].mode == 10 && X->passes[ia].nbind == 16 && !memcmp(X->passes[ia].type, "PTTTTTBBITTTBBBT", 16) && X->passes[ia].ref[8] == -4) PADD(X->passes[ia++]);   /* (TEST81) the lean gmont too */
  CAPP(-4, CI_C0 + 6, 1, 60);                                                        /* the generated frame right after the mix */
  for (uint32_t i = ia; i < X->npasses; i++) PADD(X->passes[i]);
  CAPP(-4, CI_C0 + 7, 1, 60); CAPP(CI(CI_W), CI_C0 + 8, 2, 60); CAPP(-4, CI_C0 + 7, 9, 1);   /* (TEST80) w again at the end */                              /* final generated frame, then disarm */
  #undef CAPP
  for (int c = 0; c < CB_NCAP; c++) g_cb_capimg[c] = CI(CI_C0 + c);
  if (n != X->npasses + ncopy + (uint32_t)nk + 7 + CB_NCAPP + (uint32_t)ngp || igd_x < 0) return cb_fail("internal: pass count");
  #undef PADD
  /* ---- memory. Lifetime of every new image over the pass order (real list first, then the mid list: the array order) */
  static int fu[4096], lu[4096];
  for (uint32_t m = 0; m < ni; m++) { fu[m] = 1 << 30; lu[m] = -1; }
  for (uint32_t i = 0; i < n; i++) for (int j = 0; j < g_xp[i].nbind; j++) { int m = g_xp[i].ref[j]; char ty = g_xp[i].type[j];
    if (ty == 'U' || ty == 'P' || m < (int)X->nimages || (uint32_t)m >= ni) continue;
    if ((int)i < fu[m]) fu[m] = (int)i;
    if ((int)i > lu[m]) lu[m] = (int)i; }
  for (uint32_t m = X->nimages; m < X->nimages + nli; m++) if (lu[m] >= 0) {   /* first use is a read: state kept between frames -> persistent */
    const struct lp_pass *p = &g_xp[fu[m]]; for (int j = 0; j < p->nbind; j++) if (p->ref[j] == (int)m && p->type[j] == 'T') {
      for (uint32_t i = 0; i < L->nimages; i++) if (imap[i] == (int)m) pers[i] = 1; } }
  { uint32_t nr = 0, nm = 0; for (uint32_t i = 0; i < n; i++) { if (g_xp[i].mode == 10) nm++; else if (g_xp[i].mode != 4) nr++; }   /* list sizes: <= 60 words a pass */
    if (nr * 60 + 400 > 0x8000 / 4 || nm * 60 + 400 > 0x10000 / 4) return cb_fail("lists too long"); }
  /* fixed: tables, extra code, w in the rest of KEY */
  uint64_t tb = 2ULL * LP_NVAR * n * X->table_sz; tb = (tb + 0xffff) & ~0xffffULL;
  uint32_t cbl = (sizeof CB_CODE + 255) & ~255u;
  /* (RC12) code: combo | chain | MG code (Guard-section kernels; shared when the chain is MihawkGen) | Guard of guard_k.h */
  uint32_t gmo = mg ? cbl : ((cbl + L->code_len + 255) & ~255u), gdo = ((mg ? cbl + L->code_len : gmo + GP->code_len) + 255) & ~255u;
  g_xcode_len = ngp ? gdo + (uint32_t)sizeof GDK_CODE : cbl + L->code_len;
  uint32_t fix = CB_FIX.a + (uint32_t)tb; uint32_t xoff = fix; fix += (g_xcode_len + 0xffff) & ~0xffffu;
  g_xi[cbi + CI_W].off = fix; fix += g_xi[cbi + CI_W].size;
  g_xi[cbi + CI_ZB].off = fix; fix += g_xi[cbi + CI_ZB].size; g_cb_zb = cbi + CI_ZB;   /* kept between frames (cb_zm zeroes it) */
  g_xi[cbi + CI_HOLD].off = fix; fix += g_xi[cbi + CI_HOLD].size; g_cb_hold = (int16_t)(cbi + CI_HOLD);   /* (TEST80) kept between frames */
  uint32_t scr_off = 0, scr_bytes = 0;                                               /* spill area (only if a chain kernel uses scratch) */
  if (scr_need) { scr_bytes = (uint32_t)(((uint64_t)L->scr_waves * L->scr_wave + 0xffff) & ~0xffffULL); scr_off = fix; fix += scr_bytes; }
  if (fix > CB_FIX.b) return cb_fail(scr_need ? "no room for the tables + spill area" : "no room for the tables");
  g_xcode_off = (uint32_t)X->off_images + xoff;                                      /* va-relative */
  /* persistent: the 3 history slots of the alpha outputs */
  uint32_t pr = 0, pa = CB_PERS[0].a, npers = 0;
  for (uint32_t i = 0; i < L->nimages; i++) if (imap[i] >= 0 && pers[i]) { npers++; struct lp_image *m = &g_xi[imap[i]]; uint32_t sz = (m->size + 0xffff) & ~0xffffu;
    while (pr < sizeof CB_PERS / sizeof CB_PERS[0] && pa + sz > CB_PERS[pr].b) { pr++; if (pr < sizeof CB_PERS / sizeof CB_PERS[0]) pa = CB_PERS[pr].a; }
    if (pr >= sizeof CB_PERS / sizeof CB_PERS[0]) return cb_fail("no room for the Lossless history");
#ifdef CB_HOST
    printf("pers %u %ux%u f%u sz %#x -> %#x\n", imap[i], m->w, m->h, m->fmt, sz, pa);
#endif
    m->off = pa; pa += sz; }
  uint32_t pa_hist = pa, pr_hist = pr;
  for (int c = 0; c < CB_NCAP; c++) { struct lp_image *m = &g_xi[cbi + CI_C0 + c]; uint32_t sz = (m->size + 0xffff) & ~0xffffu;   /* (TEST79) capture */
    /* (TEST80) never in the 4th dead range (0x5b10000..): the TEST79 w capture placed there came back overwritten (cb1_w) */
    while (pr < 3 && pa + sz > CB_PERS[pr].b) { pr++; if (pr < 3) pa = CB_PERS[pr].a; }
    if (pr < 3) { m->off = pa; pa += sz; }
    else { if (fix + sz > CB_FIX.b) return cb_fail("no room for the combo capture"); m->off = fix; fix += sz; }
#ifdef CB_HOST
    printf("cap %d -> %#x\n", c, m->off);
#endif
  }
  /* temporaries: first fit by lifetime in DA+DB+rest of IDXA; all must be dead before vg_sync_gdec */
  const struct cb_rg HP[3] = {CB_SCR, CB_CAP[0], {fix, CB_FIX.b}};   /* heap 0 only for images dead before vg_sync_gdec */
  uint32_t peak = CB_SCR.a, peak2 = fix, nplace = 0, ncap = 0; static uint32_t ord[4096];
  for (uint32_t m = X->nimages; m < ni; m++) if (g_xi[m].off == 0xffffffffu) { if (lu[m] < 0) { g_xi[m].off = CB_SCR.a; g_xi[m].size = 0; continue; } ord[nplace++] = m; }
  for (uint32_t a = 0; a < nplace; a++) for (uint32_t b = a + 1; b < nplace; b++) if (fu[ord[b]] < fu[ord[a]] || (fu[ord[b]] == fu[ord[a]] && g_xi[ord[b]].size > g_xi[ord[a]].size)) { uint32_t t = ord[a]; ord[a] = ord[b]; ord[b] = t; }
  for (uint32_t a = 0; a < nplace; a++) { uint32_t m = ord[a], sz = (g_xi[m].size + 0xffff) & ~0xffffu;
    uint32_t at = 0; int hp;
    for (hp = lu[m] >= igd_x ? 1 : 0; hp < 3; hp++) { at = HP[hp].a;
      for (int moved = 1; moved;) { moved = 0;
        for (uint32_t b = 0; b < a; b++) { uint32_t o = ord[b]; uint32_t osz = (g_xi[o].size + 0xffff) & ~0xffffu;
          if (fu[o] <= lu[m] && fu[m] <= lu[o] && cb_ov(at, at + sz, g_xi[o].off, g_xi[o].off + osz)) { at = g_xi[o].off + osz; moved = 1; } } }
      if (at + sz <= HP[hp].b) break; }
    if (hp == 3) { snprintf(g_combo_why, sizeof g_combo_why, "no room for the Lossless temporaries (%u KiB image)", sz >> 10); return 0; }
#ifdef CB_HOST
    printf("tmp %u %ux%u f%u sz %#x life %d..%d -> heap %d %#x\n", m, g_xi[m].w, g_xi[m].h, g_xi[m].fmt, sz, fu[m], lu[m], hp, at);
#endif
    g_xi[m].off = at; if (hp == 0 && at + sz > peak) peak = at + sz; if (hp == 2 && at + sz > peak2) peak2 = at + sz;
    if (hp == 1) ncap++; }
  /* extra code: combo kernels, then the pack's code; hipatch positions of both */
  g_xcode = calloc(1, g_xcode_len); g_xhi = malloc((sizeof CB_HIPATCH / 4 + L->nhipatch + GP->nhipatch + sizeof GDK_HI / 2 + 1) * 4);
  if (!g_xcode || !g_xhi) return cb_fail("out of memory");
  memcpy(g_xcode, CB_CODE, sizeof CB_CODE); memcpy(g_xcode + cbl, L->code, L->code_len);
  g_xnhi = 0; for (unsigned j = 0; j < sizeof CB_HIPATCH / 4; j++) g_xhi[g_xnhi++] = CB_HIPATCH[j];
  for (uint32_t j = 0; j < L->nhipatch; j++) { if (L->hipatch[j] >= L->code_len / 4) return cb_fail("pack: bad hipatch"); g_xhi[g_xnhi++] = cbl / 4 + L->hipatch[j]; }
  for (int c = 0; c < CB_NK; c++) g_xk[X->nkernels + c].off += g_xcode_off;
  if (ngp) {   /* (RC12) Guard section code + hipatch */
    if (!mg) { memcpy(g_xcode + gmo, GP->code, GP->code_len); for (uint32_t j = 0; j < GP->nhipatch; j++) g_xhi[g_xnhi++] = gmo / 4 + GP->hipatch[j]; }
    memcpy(g_xcode + gdo, GDK_CODE, sizeof GDK_CODE); for (unsigned j = 0; j < sizeof GDK_HI / 2; j++) g_xhi[g_xnhi++] = gdo / 4 + GDK_HI[j];
    for (int j = 0; j < 5; j++) g_xk[gk0 + j].off = GP->kernels[GP->passes[gq - 5 + j].k].off + g_xcode_off + gmo;
    g_xk[gk0 + 5].off = g_xcode_off + gdo; g_xk[gk0 + 5].rsrc1 = GDK_R1; g_xk[gk0 + 5].rsrc2 = GDK_R2; }
  for (uint32_t k = 0; k < L->nkernels; k++) if (kmap[k] >= 0) { if (L->kernels[k].off >= L->code_len) return cb_fail("pack: bad kernel offset"); g_xk[kmap[k]].off = L->kernels[k].off + g_xcode_off + cbl; }
  /* the pipe */
  EXL = *X;
  EXL.kernels = g_xk; EXL.images = g_xi; EXL.passes = g_xp; EXL.consts = g_xcon;
  EXL.nkernels = gk0 + (uint32_t)ngp; EXL.nimages = ni; EXL.npasses = n;
  EXL.off_tables = X->off_images + CB_FIX.a;
  if (mg) { EXL.init = L->init; EXL.init_len = L->init_len; EXL.init_img = imap[L->init_img]; }   /* the weights: uploaded with the pipe (lp upload "pesos") */
  if (scr_need) { EXL.off_scratch = X->off_images + scr_off; EXL.scr_waves = L->scr_waves; EXL.scr_wave = L->scr_wave; }   /* the list then saves/sets/restores COMPUTE_TMPRING_SIZE (lp_build_stream) */
  g_cb_npl = (uint32_t)nk; g_cb_nmid = 0; for (uint32_t i = 0; i < n; i++) if (g_xp[i].mode == 10) g_cb_nmid++; g_cb_nimg = nli;
  snprintf(g_combo_map, sizeof g_combo_map, "history %u images up to %#x (region %u), temporary %u images peak %#x..%#x (%.2f MiB of %.2f), %u in the capture area, rest of KEY up to %#x, tables %#lx (%lu KiB), extra code %#x (%u bytes: combo %u + pack %u), w %#x, spill %#x (%u KiB), %u psbc kernels",
           npers, pa_hist, pr_hist, nplace, CB_SCR.a, peak, (peak - CB_SCR.a) / 1048576.0, (CB_SCR.b - CB_SCR.a) / 1048576.0, ncap, peak2,
           (unsigned long)EXL.off_tables, (unsigned long)(tb >> 10), g_xcode_off, g_xcode_len, (unsigned)sizeof CB_CODE, L->code_len, g_xi[cbi + CI_W].off, scr_off, scr_bytes >> 10, npsbc);
  if (mg) snprintf(g_combo_why, sizeof g_combo_why, "ok: %u MihawkGen passes%s, %u kernels, %u passes in all", (unsigned)nk, ngp ? (g_cb_guard == 3 ? " + Guard head band (6)" : g_cb_guard == 2 ? " + Guard character only (6)" : " + Guard (6)") : "", nlk, n);
  else snprintf(g_combo_why, sizeof g_combo_why, "ok: %u LSFG passes (%d real + %d mid)%s, %u kernels, %u passes in all", (unsigned)nk, nreal, nk - nreal, ngp ? (g_cb_guard == 3 ? " + Guard head band (6)" : g_cb_guard == 2 ? " + Guard character only (6)" : " + Guard (6)") : "", nlk, n);
  g_combo_ok = 1;
  #undef CI
  return 1;
}
#ifndef CB_HOST
/* Uploads the extra code (with the high address bits) when EXL is the pipe. */
static int cb_upload_code(pid_t pid, FILE *f) {
  uint8_t *c = malloc(g_xcode_len); if (!c) return 0;
  memcpy(c, g_xcode, g_xcode_len); uint32_t hi = (uint32_t)(g_va >> 32);
  for (uint32_t j = 0; j < g_xnhi; j++) { uint32_t *w = (uint32_t *)c + g_xhi[j]; *w = (*w & 0xffff0000u) | (hi & 0xffffu); }
  int ok = upload(pid, g_va + g_xcode_off, c, g_xcode_len, f, "combo code") == 0;
  { static uint8_t z[0x10000]; if (ok) ok = upload(pid, lp_img_addr((int)g_cb_zb), z, sizeof z, f, "car seed") == 0;   /* histogram starts at zero */
    for (uint32_t o = 0; ok && g_cb_hold >= 0 && o < 0xc0000; o += sizeof z) ok = upload(pid, lp_img_addr((int)g_cb_hold) + o, z, sizeof z, f, o ? 0 : "character safe area (zeros)") == 0; }   /* (TEST80) */
  if (ok) { uint32_t a[4]; kernel_proc_copyout(pid, g_va + g_xcode_off, a, 16); ok = !memcmp(a, c, 16); }
  free(c); return ok;
}
/* (TEST79) combo capture: arms the copy passes for one mid frame (EXT 104 = new number), waits for the disarm (EXT 105),
 * then saves the 8 images as /data/lpz/cb<N>_<name>.rgba (480x270 rgba8). */
static int cb_capture(pid_t pid, FILE *f) {
  static uint32_t tok = 0x4c500000u; static int ncap = 0; int ei = -1;
  for (uint32_t i = 0; i < g_lp->nimages; i++) if (g_lp->images[i].w == 64 && g_lp->images[i].h == 1 && g_lp->images[i].fmt == 22) ei = (int)i;
  if (ei < 0) { fprintf(f, "combo capture: no EXT\n"); return 0; }
  uint32_t done = 0; kernel_proc_copyout(pid, lp_img_addr(ei) + CB_EXT_CAPDONE * 4, &done, 4);
  tok++; if (tok == done) tok++;
  kernel_proc_copyin(pid, &tok, lp_img_addr(ei) + CB_EXT_CAPREQ * 4, 4);
  int i; for (i = 0; i < 300; i++) { usleep(5000); kernel_proc_copyout(pid, lp_img_addr(ei) + CB_EXT_CAPDONE * 4, &done, 4); if (done == tok) break; }
  if (done != tok) { fprintf(f, "combo capture: the middle did not run in 1.5 s (generator stopped?)\n"); return 0; }
  usleep(5000);
  ncap++; static uint8_t row[512 * 270 * 4], out[480 * 270 * 4]; char nm[64], lst[400]; int nl = 0; lst[0] = 0;
  for (int c = 0; c < CB_NCAP; c++) {
    if (kernel_proc_copyout(pid, lp_img_addr(g_cb_capimg[c]), row, sizeof row)) { fprintf(f, "combo capture: reading %s failed\n", CB_CAPN[c]); continue; }
    for (int y = 0; y < 270; y++) memcpy(out + y * 480 * 4, row + y * 512 * 4, 480 * 4);
    snprintf(nm, sizeof nm, "/data/lpz/cb%d_%s.rgba", ncap, CB_CAPN[c]);
    FILE *o = fopen(nm, "wb"); if (o) { fwrite(out, 1, sizeof out, o); fclose(o); }
    nl += snprintf(lst + nl, sizeof lst - (size_t)nl, " %s", nm + 10); if (nl >= (int)sizeof lst) nl = (int)sizeof lst - 1; }
  fprintf(f, "combo capture %d (%d ms to the frame): 480x270 rgba8:%s | v = V in 16 bits (v*32+32768: r+g*256 = x, b+a*256 = y, px of Q), z = bits of the float, w in r; G where w>0 = (h_gmont - (1-w)*l)/w\n", ncap, (i + 1) * 5, lst);
  return 1;
}
/* State for the menu (menu_big.h, included earlier): Lossless greyed out with a reason when the combo cannot run. */
static void cb_menu_sync(void) {
  g_cbm_bad = !g_has_lsfg || g_combo_block || (g_combo_built && !g_combo_ok); g_cbm_crash = g_has_lsfg && g_combo_crash;
  snprintf(g_cbm_why, sizeof g_cbm_why, "%s", !g_has_lsfg ? "needs your lossless.pack" : g_combo_crash ? "blocked: last session crashed - restart game" : g_combo_block ? "turned off after a crash (restart the game)" : g_combo_why);
}
#endif
