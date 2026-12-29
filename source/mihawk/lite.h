/* Copyright (C) 2026 LPZ - SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* (TEST81-LITE) XRS Lite: a lighter mid frame (xrs/lite/lt_*.comp; bench: fg_viagem/leve). Added to EXB as extra mid passes right
 * after gmont lean; tune "lite 1" swaps the mid list: the flow chain, rg_*, gdec/decb, gmont, mbl, lens, rl*, lw*, lap and
 * rg_msk..rg_sol stay out, the Lite passes go in (gate, vg_ext, hudm/hudd, minimap, pan, icons and the counter/menu passes stay).
 * "lite 0" = the TEST81 mid list exactly (the Lite passes stay out). Only the mid list changes: the switch goes through the
 * 3-step rebuild of tune_tick (the list in use is never rewritten while it runs). Not with the combo (EXL is built from EXI).
 * Memory: only dead areas of the XRS pipe that the Lite mid list does not use otherwise: CB_SCR (DA/DB/rest of IDXA: gdec and
 * gmont only, both out with lite 1), CB_FIX (rest of KEY) and CB_CAP (capture images: capture and bench refused with lite 1).
 * Never the vector copies (images 8..11). Pipe size unchanged (94 MiB).
 * (TEST85-LITE) = TEST82-LITE (memory layout, pass list, last pass) with lt_cam swapped for lt_cj + the TEST84 lt_cq, nothing else:
 * TEST83/84 (LRG..S1 moved to 0x1080000 + lt_cap + capture area in image 5) crashed on the first Lite list; TEST82 ran.
 * (TEST86-LITE) TEST85's Lite images and places stay. New: g_lite_on bits (1 Lite, 2 "Lite + XRS", 4 game camera):
 *  - lite_cam 0 (default): lt_cj leaves the list and LRG[12] is zeroed at the switch -> lt_cq takes its existing fallback (game vectors);
 *  - lite_xrs 1 (default): the combo idea with the Lite in the Lossless role. Lite on the whole screen (lt_comp -> -4), then the combo
 *    mask (cb_in -DLT_NN, cb_zh, cb_zm, cb_a -DLITE_F, cb_f1, cb_f2: same binaries as combo_k.h except those two switches) -> w;
 *    lt_tm marks the 8x8 Q blocks with w > 0 (dilated 1 block) in EXT[640..894]; the EX gdec (same source, -DLT_TM) runs only there;
 *    decb; lt_dmw puts w in DM.z and sets EXT 103 = 1 (gmont mixes mix(Lite, XRS, w) exactly as in the combo); lt_rst sets it back to 0.
 *    The combo's mask images reuse the Lite's own dead space (CB_SCR after lt_comp; NQ/N1Q are the mask's N/N1); w, the car seed and
 *    the character hold go to the rest of KEY after the Lite (0x10a0000..0x1230000; written only by the bench, refused while Lite runs).
 *  - lt_clr + lt_nq -> lt_cn; lt_splat pre-reduces in shared memory (same Z buffer); lt_comp without the blur. */
enum { LI_ZB, LI_VM, LI_VN, LI_DM, LI_ZQ, LI_NQ, LI_N1Q, LI_CQ, LI_HM, LI_LRG, LI_TL, LI_LW, LI_S0, LI_S1, LI_VC, LI_Z, LI_L, LI_M0, LI_H, LI_P, LI_W, LI_CZB, LI_HOLD, LI_N };
#define LI_N1 LI_VC   /* (TEST86-LITE) images from here on: only the "Lite + XRS" list uses them */
static const struct lp_image LT_IMG[LI_N] = {
  {0x1690000, 0x400000, 0x400000, 1, 5, 0},     /* ZB: 2 x 960x540 u32 (middle depth, N depth) - buffer */
  {0x1a90000, 0x200000, 960, 540, 29, 0},       /* VM rg16f (vector at the middle) */
  {0x1c90000, 0x200000, 960, 540, 29, 0},       /* VN rg16f (vector at N) */
  {0x1e90000, 0x400000, 960, 540, 71, 0},       /* DM rgba16f (v, N+1 weight, light gain) */
  {0x2290000, 0x200000, 960, 540, 22, 0},       /* ZQ r32f (|depth|, sign = blur) -> ends 0x2490000 < CB_SCR end 0x24e0000 */
  {0x4670000, 0x200000, 960, 540, 56, 0},       /* NQ rgba8 (N at Q) */
  {0x4870000, 0x200000, 960, 540, 56, 0},       /* N1Q rgba8 */
  {0x4a70000, 0x200000, 960, 540, 29, 0},       /* CQ rg16f (camera field) */
  {0x4c70000, 0x40000, 240, 135, 56, 27},       /* HM rgba8 240x135 (r game HUD, g LPZ box/menu/minimap) -> ends 0x4cb0000 = CB_CAP end */
  {0x1000000, 0x40000, 0x40000, 1, 5, 0},       /* LRG: (TEST85-LITE) lt_cj's game camera (ring + chosen pair R, T) - buffer, TEST82 place */
  {0x1040000, 0x20000, 120, 68, 71, 27},        /* TL rgba16f (tiles) */
  {0x1060000, 0x20000, 120, 68, 71, 27},        /* LW rgba16f (wide light, premultiplied) */
  {0x1080000, 0x10000, 120, 68, 29, 27},        /* S0 rg16f (jump flood ping) */
  {0x1090000, 0x10000, 120, 68, 29, 27},        /* S1 rg16f (pong) -> ends 0x10a0000 < CB_FIX end 0x1650000 */
  /* (TEST86-LITE) combo mask (formats = combo.h CIM). CB_SCR: born after lt_comp, dead before lt_gdec_tm (which writes DA/DB there) */
  {0x1690000, 0x400000, 960, 540, 71, 0},       /* VC rgba16f (V, C)      on ZB (dead after lt_fill) */
  {0x1a90000, 0x200000, 960, 540, 22, 0},       /* Z r32f                 on VM */
  {0x1c90000, 0x200000, 960, 540, 56, 0},       /* L rgba8 (Lite at Q)    on VN */
  {0x1e90000, 0x400000, 960, 540, 71, 0},       /* M0 rgba16f             on DM (dead after lt_comp) */
  {0x2290000, 0xc0000, 960, 540, 1, 27},        /* H r8 (game HUD)        on ZQ */
  {0x2350000, 0xc0000, 960, 540, 1, 27},        /* P r8 (morphology bits) on ZQ + tail -> ends 0x2410000 < 0x24e0000 */
  /* rest of KEY after S1: w (until lt_dmw, after the gdec) and the two images kept between frames */
  {0x10a0000, 0xc0000, 960, 540, 1, 27},        /* W r8 */
  {0x1160000, 0x10000, 4108, 1, 22, 0},         /* CZB: own-car seed histogram + zmed (persistent; zeroed when the list turns on) */
  {0x1170000, 0xc0000, 960, 540, 1, 27},        /* HOLD r8 character hold (persistent; zeroed when the list turns on) -> ends 0x1230000 */
};
static int g_lt_ok, g_lt_img0; static char g_lt_why[200];
static int lt_fail(const char *w) { g_lt_ok = 0; snprintf(g_lt_why, sizeof g_lt_why, "%s", w); return 0; }
/* kernels of the TEST81 mid list that stay with lite 1: gate (23), vg_clear (0), vg_ext (1), hudm (24), hudd (25), minimap (26, 27),
 * pan map (28), the counter/menu passes (57, 59, 60) and the icons (EX_KW_N).
 * (TEST86-LITE) per list kind m (g_lite_on bits): lt_cj only with the game camera (4); with "Lite + XRS" (2) also rg_cam/rg_mov/rg_lab
 * (37-39: the camera of the mask's C and the gdec's rigid table), decb (30), gmont full/lean (EX_KW_N + 1/2) and the lite2_k.h kernels.
 * The EX gdec (40) never: lt_gdec_tm replaces it. */
static int lt_keep_m(uint32_t k, int m) {
  if (k >= LT2_K0) return (m & 2) != 0;
  if (k >= LT_K0) return k != LT_K0 + LTK_CJ || (m & 4) != 0;
  if (k == EX_KW_N) return 1;
  if ((m & 2) && (k == EX_KW_N + 1 || k == EX_KW_N + 2 || k == 37 || k == 38 || k == 39 || k == 30)) return 1;
  if (k >= EX_KW_N) return 0;   /* gmont full/lean, bench capture */
  return k == 23 || k == 0 || k == 1 || k == 24 || k == 25 || k == 26 || k == 27 || k == 28 || k == 57 || k == 59 || k == 60;
}
static int lt_keep(uint32_t k) { return lt_keep_m(k, g_lite_on); }
/* (TEST86-LITE) memory proof of one list kind m over the effective pass order (the passes lp_mid_in keeps, in array order; real
 * passes always run). (1) an EXB image that overlaps a Lite image: allowed only for the capture/bench images (15..22, refused while
 * the Lite runs), vg_clear's heads (k0, the Lite images start 0x40000+ past its hosts) or DA/DB (62/63) when every user of them comes
 * after the last user of every Lite image they overlap and their first user writes them (lt_gdec_tm, then gmont reads); otherwise no
 * kept pass may use it. (2) two Lite images that overlap: their use intervals must not meet, and the later one starts with a write.
 * (3) the persistent ones (LRG, CZB, HOLD) overlap nothing. */
static int lt_mem_check(const struct lp_pass *P, uint32_t n, int m) {
  static int ord[256]; int no = 0;
  for (uint32_t i = 0; i < n; i++) { const struct lp_pass *p = &P[i]; if (p->mode == 10 && !lt_keep_m(p->k, m)) continue; ord[no++] = (int)i; }
  int fu[LI_N], lu[LI_N], fw[LI_N];
  for (int r = 0; r < LI_N; r++) { fu[r] = 1 << 30; lu[r] = -1; fw[r] = 0; }
  for (int o = 0; o < no; o++) { const struct lp_pass *p = &P[ord[o]];
    for (int j = 0; j < p->nbind; j++) { int r = p->ref[j] - g_lt_img0; if (p->type[j] == 'P' || p->type[j] == 'U' || p->ref[j] < 0 || r < 0 || r >= LI_N) continue;
      if (o < fu[r]) { fu[r] = o; fw[r] = p->type[j] == 'I' || (p->type[j] == 'B' && p->k >= LT_K0); }   /* Lite 'B' first users clear/accumulate */
      if (o > lu[r]) lu[r] = o; } }
  for (uint32_t i = 0; i < (uint32_t)g_lt_img0; i++) { const struct lp_image *im = &EXB.images[i];
    if (!im->size || (i >= 15 && i <= 22) || (int)i >= g_bc_img0) continue;
    for (int r = 0; r < LI_N; r++) { if (lu[r] < 0 || !(im->off < LT_IMG[r].off + LT_IMG[r].size && im->off + im->size > LT_IMG[r].off)) continue;
      int ifu = 1 << 30, ilu = -1, iw = 0;
      for (int o = 0; o < no; o++) { const struct lp_pass *p = &P[ord[o]];
        for (int j = 0; j < p->nbind; j++) { if (p->ref[j] != (int16_t)i || p->type[j] == 'P' || p->type[j] == 'U') continue;
          if (p->mode == 10 && p->k == 0 && LT_IMG[r].off >= im->off + 0x40000) continue;
          if (o < ifu) { ifu = o; iw = p->k == LT2_K0 + LT2K_GDEC_TM && (j == 13 || j == 14); }
          if (o > ilu) ilu = o; } }
      if (ilu < 0) continue;
      if ((i == 62 || i == 63) && iw && ifu > lu[r]) continue;
      snprintf(g_lt_why, sizeof g_lt_why, "list %d: free area in use in the XRS pipe: image %u (passes %d..%d) x Lite %d (%d..%d)", m, i, ifu, ilu, r, fu[r], lu[r]); return 0; } }
  for (int r = 0; r < LI_N; r++) for (int q = r + 1; q < LI_N; q++) {
    if (!(LT_IMG[r].off < LT_IMG[q].off + LT_IMG[q].size && LT_IMG[q].off < LT_IMG[r].off + LT_IMG[r].size)) continue;
    if (r == LI_LRG || q == LI_LRG || r == LI_CZB || q == LI_CZB || r == LI_HOLD || q == LI_HOLD) { snprintf(g_lt_why, sizeof g_lt_why, "persistent Lite images overlap (%d, %d)", r, q); return 0; }
    if (lu[r] < 0 || lu[q] < 0) continue;
    int a = fu[r] < fu[q] ? r : q, b = a == r ? q : r;
    if (!(lu[a] < fu[b]) || !fw[b]) { snprintf(g_lt_why, sizeof g_lt_why, "list %d: Lite images %d (%d..%d) and %d (%d..%d) overlap", m, a, fu[a], lu[a], b, fu[b], lu[b]); return 0; } }
  return 1;
}
static int lt_build(void) {
  g_lt_ok = 0;
  if (!g_bc_ok || EXB.nkernels != EX_KW_N + 4) return lt_fail("no EXB pipe");
  if (EXB.nimages + LI_N > 128) return lt_fail("too many images");
  /* the passes the Lite reads from: gmont lean, hudd (-> hudm), the EXT buffer; (TEST86-LITE) pan (Lite position), rg_lab, gdec, gmont full */
  int igl = -1, igf = -1, ipan = -1, ilab = -1, igd = -1, r_hudm = -1;
  for (uint32_t i = 0; i < EXB.npasses; i++) { const struct lp_pass *p = &EXB.passes[i]; if (p->mode != 10) continue;
    if (p->k == EX_KW_N + 2) igl = (int)i;
    if (p->k == EX_KW_N + 1) igf = (int)i;
    if (p->k == 28) ipan = (int)i;
    if (p->k == 39) ilab = (int)i;
    if (p->k == 40) igd = (int)i; }
  if (igl < 0 || igf != igl - 1) return lt_fail("light gmont not found");
  if (ipan < 0 || ilab < ipan || igd != ilab + 1 || EXB.passes[igd + 1].k != 30 || igf != igd + 2) return lt_fail("order pan/rg_lab/gdec/decb/gmont changed");
  const struct lp_pass *gl = &EXB.passes[igl], *gd = &EXB.passes[igd];
  const int16_t r_ext = gl->ref[6], r_hudd = gl->ref[9], r_rg = gl->ref[12], r_dm = gl->ref[15];
  if (gd->nbind != 16 || memcmp(gd->type, "PTTTTTBBITTTBBBI", 16) || gd->ref[6] != r_ext || gd->ref[13] != 62 || gd->ref[14] != 63 || gd->ref[15] != r_dm || r_rg != 58) return lt_fail("gdec changed");
  if (EXB.images[r_dm].w != 960 || EXB.images[r_dm].h != 540 || EXB.images[r_dm].fmt != 71) return lt_fail("DM changed");
  for (uint32_t i = 0; i < EXB.npasses; i++) { const struct lp_pass *p = &EXB.passes[i];   /* vg_sync_hudd: hudm -> hudd */
    if (p->mode == 10 && p->k == 25 && p->nbind == 3 && !memcmp(p->type, "TBI", 3) && p->ref[2] == r_hudd && p->ref[0] >= 0) r_hudm = p->ref[0]; }
  if (r_hudm < 0 || EXB.images[r_hudm].w != 240 || EXB.images[r_hudm].h != 135 || EXB.images[r_hudd].w != 240) return lt_fail("hudm/hudd changed");
  if (EXB.images[r_ext].w != 64 || EXB.images[r_ext].fmt != 22) return lt_fail("EXT changed");
  for (int r = 0; r < LI_N; r++) {   /* inside the 3 dead areas */
    uint32_t a = LT_IMG[r].off, b = a + LT_IMG[r].size;
    int in = (a >= 0x1690000 && b <= 0x24e0000) || (a >= 0x1000000 && b <= 0x1650000) || (a >= 0x4670000 && b <= 0x4cb0000);
    if (!in) return lt_fail("image outside the dead areas"); }
  g_lt_img0 = (int)EXB.nimages;
  memcpy(g_bci + g_lt_img0, LT_IMG, sizeof LT_IMG);
  for (int k = 0; k < LT_NK; k++) { g_bck[LT_K0 + k] = LT_KERNELS[k]; g_bck[LT_K0 + k].off += XC_OFF + XC_LT; }
  for (int k = 0; k < LT2_NK; k++) { g_bck[LT2_K0 + k] = LT2_KERNELS[k]; g_bck[LT2_K0 + k].off += XC2_OFF; }
  /* passes */
  #define LI(x) ((int16_t)(g_lt_img0 + (x)))
  struct lp_pass L[24], M[12], D[1], R[1]; int nl = 0, nm = 0, nd = 0, nr = 0;
  #define LPX(A, cnt, K0, kk, gx_, gy_, ty, ...) do { struct lp_pass q; memset(&q, 0, sizeof q); static const int16_t R_[] = {__VA_ARGS__}; \
    q.k = (uint8_t)((K0) + (kk)); q.mode = 10; q.nbind = (uint8_t)strlen(ty); memcpy(q.type, ty, q.nbind); memcpy(q.ref, R_, sizeof R_); \
    q.gx = gx_; q.gy = gy_; q.push[0] = 0xEEEE0001u; q.push[1] = 0xEEEE0002u; q.push[5] = 0x4C424152u; A[cnt++] = q; } while (0)
  #define LP(kk, gx_, gy_, ty, ...) LPX(L, nl, LT_K0, kk, gx_, gy_, ty, __VA_ARGS__)
  #define LM(kk, gx_, gy_, ty, ...) LPX(M, nm, LT2_K0, kk, gx_, gy_, ty, __VA_ARGS__)
  /* placeholders: 1000 + LI_x = Lite image, 900 = EXT, 901 = hudd, 902 = hudm, 903 = rg (58), 904 = DM (64) */
  LP(LTK_CN,    120, 68, "BIIBTTII", 1000 + LI_ZB, 1000 + LI_VM, 1000 + LI_VN, -11, -1, -2, 1000 + LI_NQ, 1000 + LI_N1Q);   /* (TEST86-LITE) lt_clr + lt_nq */
  /* (TEST85-LITE) lt_cam -> lt_cj (the game's camera, one wave of 32, 512 B of LDS) and the TEST84 lt_cq (+ game vectors as fallback) */
  LP(LTK_CJ,    1, 1,    "TTBBB", -20, -21, 900, 1000 + LI_LRG, -11);
  LP(LTK_CQ,    120, 68, "TBBIBT", -21, 900, 1000 + LI_LRG, 1000 + LI_CQ, -11, -20);
  LP(LTK_HM,    30, 17,  "TBBI",  902, 900, -11, 1000 + LI_HM);
  LP(LTK_SPLAT, 288, 270, "TTBBB", -20, -21, 1000 + LI_ZB, 900, -11);
  LP(LTK_VEC,   288, 270, "TTBIIBB", -20, -21, 1000 + LI_ZB, 1000 + LI_VM, 1000 + LI_VN, 900, -11);
  LP(LTK_TILE,  15, 9,   "TTIIBB", -20, 1000 + LI_CQ, 1000 + LI_TL, 1000 + LI_S0, 900, -11);
  LP(LTK_JFA16, 15, 9,   "TIB",   1000 + LI_S0, 1000 + LI_S1, -11);
  LP(LTK_JFA8,  15, 9,   "TIB",   1000 + LI_S1, 1000 + LI_S0, -11);
  LP(LTK_JFA4,  15, 9,   "TIB",   1000 + LI_S0, 1000 + LI_S1, -11);
  LP(LTK_JFA2,  15, 9,   "TIB",   1000 + LI_S1, 1000 + LI_S0, -11);
  LP(LTK_JFA1,  15, 9,   "TIB",   1000 + LI_S0, 1000 + LI_S1, -11);
  LP(LTK_LW,    15, 9,   "TTTTIBB", 1000 + LI_NQ, 1000 + LI_N1Q, -20, 1000 + LI_CQ, 1000 + LI_LW, 900, -11);
  LP(LTK_FILL,  120, 68, "PTBTITTTTTTTTIBB", 2, -21, 1000 + LI_ZB, 1000 + LI_VM, 1000 + LI_DM, 1000 + LI_VN, 1000 + LI_CQ, 1000 + LI_NQ, 1000 + LI_N1Q,
                                     -20, 1000 + LI_LW, 1000 + LI_TL, 1000 + LI_S1, 1000 + LI_ZQ, 900, -11);
  LP(LTK_COMP,  480, 270, "PTTTTITTBB", 2, -1, -2, -22, 1000 + LI_DM, -4, 1000 + LI_ZQ, 1000 + LI_HM, 900, -11);
  /* (TEST86-LITE) "Lite + XRS": the combo mask (combo.h CP table, same order: cb_in, cb_zh, cb_zm, cb_a, cb_f1, cb_f2), L = the Lite (-4) */
  LM(LT2K_IN_N, 120, 68, "TTTTTTBBIIIIII", -1, -2, -4, -20, -21, -22, 900, 903, 1000 + LI_NQ, 1000 + LI_N1Q, 1000 + LI_L, 1000 + LI_VC, 1000 + LI_Z, 1000 + LI_H);
  LM(LT2K_ZH,   48, 38,  "TTB",   1000 + LI_VC, 1000 + LI_Z, 1000 + LI_CZB);
  LM(LT2K_ZM,   1, 1,    "B",     1000 + LI_CZB);
  LM(LT2K_A_L,  120, 68, "PTTTTTTIBB", 2, 1000 + LI_NQ, 1000 + LI_N1Q, 1000 + LI_L, 1000 + LI_VC, 1000 + LI_Z, 1000 + LI_VC, 1000 + LI_M0, 1000 + LI_CZB, 900);
  LM(LT2K_F1,   60, 34,  "TTIIB", 1000 + LI_M0, 1000 + LI_H, 1000 + LI_P, 1000 + LI_HOLD, 900);
  LM(LT2K_F2,   60, 34,  "TI",    1000 + LI_P, 1000 + LI_W);
  LM(LT2K_TM,   120, 68, "TBB",   1000 + LI_W, 900, -11);
  { struct lp_pass q = *gd; q.k = (uint8_t)(LT2_K0 + LT2K_GDEC_TM); M[nm++] = q; }   /* the EX gdec pass itself (bindings, push, barrier), early-out code */
  { struct lp_pass *A = D; int c = 0; LPX(A, c, LT2_K0, LT2K_DMW, 120, 68, "TIBB", 1000 + LI_W, 904, 900, -11); nd = c; }
  { struct lp_pass *A = R; int c = 0; LPX(A, c, LT2_K0, LT2K_RST, 1, 1, "B", 900); nr = c; }
  #undef LP
  #undef LM
  #undef LPX
  struct lp_pass *all[4] = {L, M, D, R}; int cnt[4] = {nl, nm, nd, nr};
  for (int g = 0; g < 4; g++) for (int i = 0; i < cnt[g]; i++) { struct lp_pass *q = &all[g][i];
    for (int j = 0; j < q->nbind; j++) { int16_t r = q->ref[j]; if (q->type[j] == 'P') continue;
      q->ref[j] = r >= 1000 ? LI(r - 1000) : r == 900 ? r_ext : r == 901 ? r_hudd : r == 902 ? (int16_t)r_hudm : r == 903 ? r_rg : r == 904 ? r_dm : r; } }
  L[4].push[3] = L[5].push[3] = LT_TEX;   /* splat/vec: grid trimmed to the vector texture (lp_emit) */
  L[nl - 1].push[5] = 0;                  /* lt_comp: full barrier after it (then the icons, or the mask) */
  M[nm - 2].push[5] = 0;                  /* lt_tm: full barrier before the gdec (EXT bits) */
  D[0].push[5] = 0;                       /* lt_dmw: full barrier before gmont (DM.z, EXT 103) */
  R[0].push[5] = 0;
  #undef LI
  if (EXB.npasses + (uint32_t)(nl + nm + nd + nr) > 256) return lt_fail("too many passes");
  /* order: ... pan, [Lite], lpz_clear, flow chain, rg_cam, rg_mov, rg_lab, [mask, lt_gdec_tm], gdec, decb, [lt_dmw], gmont full, gmont lean, [lt_rst], icons ...
   * lite 0 drops every k >= LT_K0 (= the TEST81 list); lite 1 keeps the same passes as TEST85 in the same order (nothing it keeps
   * lies between pan and gmont lean) */
  static struct lp_pass np[256]; uint32_t n = 0;
  for (uint32_t i = 0; i < EXB.npasses; i++) {
    if ((int)i == igf) for (int j = 0; j < nd; j++) np[n++] = D[j];
    np[n++] = EXB.passes[i];
    if ((int)i == ipan) for (int j = 0; j < nl; j++) np[n++] = L[j];
    if ((int)i == ilab) for (int j = 0; j < nm; j++) np[n++] = M[j];
    if ((int)i == igl) for (int j = 0; j < nr; j++) np[n++] = R[j]; }
  if (!lt_mem_check(np, n, 1) || !lt_mem_check(np, n, 3) || !lt_mem_check(np, n, 5) || !lt_mem_check(np, n, 7)) { g_lt_ok = 0; return 0; }
  memcpy(g_bcp, np, n * sizeof *np);
  EXB.npasses = n; EXB.nkernels = LT2_K0 + LT2_NK; EXB.nimages = (uint32_t)g_lt_img0 + LI_N;
  g_lt_ok = 1; snprintf(g_lt_why, sizeof g_lt_why, "ok: %d Lite passes after the pan (pass %d), %d of the mask + gdec by blocks, kernels at %#x and %#x, %d images in the dead areas (%u passes)",
                        nl, ipan, nm + nd + nr, XC_OFF + XC_LT, XC2_OFF, LI_N, n);
  return 1;
}
/* (TEST86-LITE) entering a list kind: what the GPU must find there. Called while no mid list runs (3-step switch, or the pipe upload).
 * Camera off: LRG[12] = 0 (lt_cq takes the game vectors; a stale 'CJOK' would bring back an old camera). "Lite + XRS": car seed and
 * character hold at zero (the bench may have written that area while the Lite was off). */
static void lt_enter(pid_t pid, FILE *f, int m) {
  if (!g_lt_ok || !m) return;
  if (!(m & 4)) { uint32_t z = 0; kernel_proc_copyin(pid, &z, lp_img_addr(g_lt_img0 + LI_LRG) + 12 * 4, 4); }
  if (m & 2) { static uint8_t z[0x10000]; int ok = 1;
    ok &= upload(pid, lp_img_addr(g_lt_img0 + LI_CZB), z, 0x10000, f, 0) == 0;
    for (uint32_t o = 0; o < 0xc0000; o += sizeof z) ok &= upload(pid, lp_img_addr(g_lt_img0 + LI_HOLD) + o, z, sizeof z, f, 0) == 0;
    if (!ok) fprintf(f, "XRS Lite + XRS: clearing seed/safe failed\n"); }
}
static const char *lt_name(uint32_t k) { return k >= LT2_K0 ? LT2_NAMES[k - LT2_K0] : LT_NAMES[k - LT_K0]; }   /* (TEST86-LITE) */
/* (TEST84-LITE) once per enable: every Lite pass with what the GPU gets (groups, threads, LDS, VGPR, wave), so a console run
 * explains itself. LDS = COMPUTE_PGM_RSRC2 bits 15..23 x 512 B; VGPR = (RSRC1 bits 0..5 + 1) x 8 (wave32) */
static void lt_log_passes(FILE *f, int t) {
  static int done; if ((done & (1 << g_lite_on)) || !g_lt_ok) return; done |= 1 << g_lite_on;   /* (TEST86-LITE) once per list kind */
  for (uint32_t i = 0; i < EXB.npasses; i++) { const struct lp_pass *p = &EXB.passes[i]; if (p->mode != 10 || p->k < LT_K0) continue;
    const struct lp_kernel *k = &EXB.kernels[p->k];
    fprintf(f, "t=%d XRS Lite: pass %u kernel %s (k%u at %#x) groups %u x %u threads %u lds %u vgpr %u rsrc %#x/%#x\n", t, i, lt_name(p->k), p->k, k->off,
            p->gx, p->gy, k->lx * k->ly * k->lz, ((k->rsrc2 >> 15) & 0x1ffu) * 512u, ((k->rsrc1 & 63u) + 1u) * 8u, k->rsrc1, k->rsrc2); }
}
/* (TEST84-LITE) camera source of the Lite (lt_cj header, LRG[0..27]): every 5 s while the Lite runs */
static void lt_log_camera(pid_t pid, FILE *f, int t) {
  static uint32_t pv[28]; uint32_t h[28];
  if (!g_lt_ok || kernel_proc_copyout(pid, lp_img_addr(g_lt_img0 + LI_LRG), h, sizeof h)) return;
  if (h[27] != 0x4C54434Au) { fprintf(f, "t=%d XRS Lite camera: lt_cj has not run yet\n", t); return; }
  uint32_t nl = h[19] - pv[19], ok = h[23] - pv[23], no = h[22] - pv[22];
  float T[3]; memcpy(T, &h[9], sizeof T);
  fprintf(f, "t=%d XRS Lite camera: %s | %u lists: game %u (par0 %u par1 %u par2 %u), game vectors %u | last: par %d points %u/%u (pairs %u %u %u) T %.3g %.3g %.3g | ring %u, %u new cameras\n",
          t, h[12] == 0x434A4F4Bu ? "game" : "game vectors (no valid camera)", nl, ok, h[24] - pv[24], h[25] - pv[25], h[26] - pv[26], no,
          (int)h[13], h[14], h[15], h[16], h[17], h[18], T[0], T[1], T[2], h[20], h[21] - pv[21]);
  memcpy(pv, h, sizeof pv);
}
/* extra code block (icons + gmont variants + bench capture + Lite) at XC_OFF; the XRS pipes (EXB and the combo EXL) need it */
/* (TEST82) every kernel that lives in the block must start on real code (TEST81-LITE sent zeros and the 16-byte check passed) */
static int xc_check(char *why, size_t n) {
  if (g_xc_nhi != sizeof IC_HIPATCH / 4 + LT_NHIPATCH) { snprintf(why, n, "block without the patches (%u)", g_xc_nhi); return 0; }
  for (uint32_t k = 0; k < EXB.nkernels; k++) { uint32_t o = EXB.kernels[k].off;
    if (o < XC_OFF || o >= XC_OFF + XC_LEN) continue;
    const uint32_t *w = (const uint32_t *)(g_xc + (o - XC_OFF)); int z = 1; for (int q = 0; q < 8; q++) if (w[q]) z = 0;
    if (z || o + 64 > XC_OFF + XC_LEN) { snprintf(why, n, "kernel %u at %#x without code", k, o); return 0; } }
  if (memcmp(g_xc, IC_CODE, sizeof IC_CODE) || memcmp(g_xc + XC_LT, LT_CODE, sizeof LT_CODE)) { snprintf(why, n, "block differs from IC/LT"); return 0; }
  for (uint32_t k = LT2_K0; k < EXB.nkernels && k < LT2_K0 + LT2_NK; k++) { uint32_t o = EXB.kernels[k].off;   /* (TEST86-LITE) second block; (TEST90 WP1) only the Lite's: the kernels "2" after them live in block 3 (final.h) */
    if (o < XC2_OFF || o + 64 > XC2_OFF + XC2_LEN) { snprintf(why, n, "kernel %u outside block 2", k); return 0; } }
  if (XC2_OFF + XC2_LEN > 0x140000u || XC2_OFF < MH_OFF_DBL + 2 * MH_DBL_SLOT) { snprintf(why, n, "no room for block 2"); return 0; }
  return 1;
}
static int xc_upload(pid_t pid, FILE *f) {
  if (!g_ic_ok) return 1;
  char why[96]; if (!xc_check(why, sizeof why)) { fprintf(f, "extra code: REFUSED (%s)\n", why); return 0; }
  static unsigned char c[XC_LEN], rb[XC_LEN]; memcpy(c, g_xc, XC_LEN); uint32_t hi = (uint32_t)(g_va >> 32);
  for (uint32_t j = 0; j < g_xc_nhi; j++) { uint32_t *w = (uint32_t *)c + g_xc_hi[j]; *w = (*w & 0xffff0000u) | (hi & 0xffffu); }
  if (upload(pid, g_va + XC_OFF, c, XC_LEN, f, "extra code") != 0) return 0;
  if (kernel_proc_copyout(pid, g_va + XC_OFF, rb, XC_LEN) || memcmp(rb, c, XC_LEN)) { fprintf(f, "extra code: check failed\n"); return 0; }   /* whole block read back */
  { static unsigned char c2[XC2_LEN], rb2[XC2_LEN]; memcpy(c2, LT2_CODE, XC2_LEN);   /* (TEST86-LITE) block 2: mask + gdec by blocks */
    for (uint32_t j = 0; j < LT2_NHIPATCH; j++) { uint32_t *w = (uint32_t *)c2 + LT2_HIPATCH[j]; *w = (*w & 0xffff0000u) | (hi & 0xffffu); }
    if (upload(pid, g_va + XC2_OFF, c2, XC2_LEN, f, "extra code 2") != 0) return 0;
    if (kernel_proc_copyout(pid, g_va + XC2_OFF, rb2, XC2_LEN) || memcmp(rb2, c2, XC2_LEN)) { fprintf(f, "extra code 2: check failed\n"); return 0; } }
  return 1;
}
