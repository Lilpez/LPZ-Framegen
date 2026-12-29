/* Copyright (C) 2026 LPZ - SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* (RC25) live tune "meio_leve" (bit mask, default 0 = the RC24b lists word for word): cuts of the standard XRS at 4K, one per bit.
 * Bits 1..64 keep the same image on the bench. 256 does not, and it touches shadows near the corners: refused (ML_ALL), kernel kept for study.
 *    1 blur: with blur2 0 the blur passes run without the blur2 code (mbl3); the one on the real frame only covers the screen-edge bands (mbl3r)
 *    2 lap3: one thread per 4x4 block (lap2: one per pixel, shared memory + barrier), only blocks that change run the pixel loop
 *    4 camera solve of the car shadows dispatched together with gdec (it was a lone 128-thread group with the rest of the GPU idle)
 *    8 gdec3: the 24 vector reads of the passing-car search only in blocks that stand still (the only ones the montage reads it from)
 *   16 gmont3 + hudd3: up to 3 HUD reads, 1 N read and 1 vector read per pixel left out where their result has weight 0
 *   32 real list: light barrier between its passes (full one at the end)
 *   64 mid list: light barrier between its passes (gate and end stay full)
 *  256 LOSSY gdec4: away from the middle of the screen half the directions of the forward search and 3 of the 5 colour taps
 * Code block XC4: between the pass tables (0x140000 + 102 passes) and the images (0x200000). Bits 1 and 32 also change the real list:
 * it is rebuilt with frame generation paused for a few frames (g_rb_force, the pause lsfg_rebuild already had for the smaller outputs). */
#include "../lsfg/meio_k.h"
#define XC4_OFF 0x1c0000u
#define XC4_LEN ((uint32_t)sizeof MK_CODE)
#define MKK0 (FK0 + FN_NK)   /* first kernel of this block in EXB */
static int g_ml_ok, g_ml_khudd = -1, g_rb_force; static char g_ml_why[120] = "not built";
static int ml_fail(const char *w) { g_ml_ok = 0; snprintf(g_ml_why, sizeof g_ml_why, "%s", w); return 0; }
static int ml_same(int ko, int kn, int grp) {   /* the kernel kn can take the place of ko in a pass */
  const struct lp_kernel *a = &EXB.kernels[ko], *b = &MK_KERNELS[kn];
  return a->npush == b->npush && ((a->rsrc2 >> 1) & 31) == ((b->rsrc2 >> 1) & 31) && !b->scratch && (!grp || (a->lx == b->lx && a->ly == b->ly)); }
static int ml_build(void) {   /* end of fn_build */
  g_ml_ok = 0; g_ml_khudd = -1;
  if (g_ex_src != &EX) return ml_fail("only with 4K output");
  if (!g_fn_ok || EXB.nkernels != (uint32_t)MKK0 || MKK0 + MK_NK > 255) return ml_fail("without block 3");
  if (EXB.off_tables + 2ULL * LP_NVAR * EXB.npasses * EXB.table_sz > XC4_OFF || XC4_OFF + XC4_LEN > EXB.off_images) return ml_fail("no room");
  int rh = -1; for (uint32_t i = 0; i < EXB.npasses; i++) if (EXB.passes[i].mode == 10 && EXB.passes[i].k == EX_KW_N + 2 && EXB.passes[i].nbind == 16) rh = EXB.passes[i].ref[9];
  for (uint32_t i = 0; i < EXB.npasses; i++) { const struct lp_pass *p = &EXB.passes[i];
    if (p->mode == 10 && p->k < EX_KW_N && p->nbind == 3 && !memcmp(p->type, "TBI", 3) && rh >= 0 && p->ref[2] == rh) g_ml_khudd = p->k; }
  if (g_ml_khudd < 0) return ml_fail("hudd not found");
  int nh = 0; for (uint32_t i = 0; i < EXB.npasses; i++) nh += EXB.passes[i].k == g_ml_khudd;
  if (nh != 1 || g_fn_kmbl < 0 || !ml_same(g_fn_kmbl, MK_MBL3, 1) || !ml_same(FK0 + FK_MBL2R, MK_MBL3R, 1) || !ml_same(g_fn_klap, MK_LAP3, 1) || !ml_same(g_fn_kcam, MK_CAM3A, 0)
      || !ml_same(g_fn_kcam, MK_CAM3B, 0) || !ml_same(g_fn_kgdec, MK_GDEC3, 1) || !ml_same(g_fn_kgdec, MK_GDEC4, 1) || !ml_same(EX_KW_N + 2, MK_GMONT3, 1) || !ml_same(g_ml_khudd, MK_HUDD3, 1)) return ml_fail("kernels do not match");
  for (int k = 0; k < MK_NK; k++) { g_bck[MKK0 + k] = MK_KERNELS[k]; g_bck[MKK0 + k].off += XC4_OFF; }
  EXB.nkernels = MKK0 + MK_NK; g_ml_ok = 1; snprintf(g_ml_why, sizeof g_ml_why, "ok: %d kernels, %u bytes at %#x", MK_NK, (unsigned)XC4_LEN, XC4_OFF);
  return 1;
}
/* what the tune asks for and this pipe can do; leve2 = the mask of the mid list it goes with. blur2 on takes bit 1 out. */
static int ml_want(int leve2) { (void)leve2; return 0; }   /* (2.0.0) meio_leve is out: the tune key is ignored, g_ml is always 0 (the RC24b lists) */
static void ml_note(FILE *f, int t) {
  int w = (int)(tune_num("meio_leve", 0.0f) + 0.5f);
  fprintf(f, "t=%d meio_leve=%d effective=%d (%s%s%s%s%s%s%s%s%s)%s%s\n", t, w, g_ml, g_ml ? "" : "nothing: RC24b lists", g_ml & ML_BLUR ? "blur " : "", g_ml & ML_LAP ? "lap3 " : "", g_ml & ML_CAM ? "camera next to gdec " : "",
          g_ml & ML_GDEC ? "gdec3 " : "", g_ml & ML_GMONT ? "gmont3 " : "", g_ml & ML_RBAR ? "light barrier in the real list " : "", g_ml & ML_MBAR ? "light barrier in the middle " : "", g_ml & ML_GD4 ? "gdec4 LOSSY" : "",
          g_ml_ok ? "" : " - without block 4: ", g_ml_ok ? "" : g_ml_why); }
/* mid list: kernel of this block for pass p (called by fn_sub first); -1 = none */
static int ml_k(const struct lp_pass *p) {
  if (!g_ml) return -1;
  if ((g_ml & ML_BLUR) && g_b2_on && p->k == g_fn_kmbl) return MK_MBL3;
  if ((g_ml & ML_LAP) && p->k == g_fn_klap) return MK_LAP3;
  if ((g_ml & ML_CAM) && p->k == g_fn_kcam) return MK_CAM3A;
  if ((g_ml & ML_GD4) && p->k == g_fn_kgdec) return MK_GDEC4;
  if ((g_ml & ML_GDEC) && p->k == g_fn_kgdec) return MK_GDEC3;
  if ((g_ml & ML_GMONT) && p->k == EX_KW_N + 2) return MK_GMONT3;
  if ((g_ml & ML_GMONT) && p->k == g_ml_khudd) return MK_HUDD3;
  return -1;
}
/* pass index of the camera when its solve has to be emitted right before pass p (= gdec), else -1 */
static int ml_cam_at(const struct lp_pass *p) {
  if (!(g_ml & ML_CAM) || g_lp != &EXB || p->k != g_fn_kgdec) return -1;
  for (uint32_t i = 0; i < EXB.npasses; i++) if (EXB.passes[i].mode == 10 && EXB.passes[i].k == g_fn_kcam) return (int)i;
  return -1;
}
static uint8_t ml_camb(void) { return (uint8_t)(MKK0 + MK_CAM3B); }
/* real list: mbl2r -> mbl3r on the edge bands only (left/right columns, then top/bottom rows; the shader maps the groups back) */
static const struct lp_pass *ml_real(const struct lp_pass *p, struct lp_pass *q) {
  if (g_lp != &EXB || !(g_ml & ML_BLUR) || p->k != FK0 + FK_MBL2R) return p;
  const int GX = 240, GY = 135, BX = 576 / 16 + 1, BY = (172 + 15) / 16 + 1, n = 2 * BX * GY + (GX - 2 * BX) * 2 * BY;   /* same numbers as mbl2.glsl at 3840x2160 */
  *q = *p; q->k = (uint8_t)(MKK0 + MK_MBL3R); q->gx = 128; q->gy = (uint16_t)((n + 127) / 128); return q;
}
static int ml_upload(pid_t pid, FILE *f) {   /* after block 3: patch, upload, read back */
  if (!g_ml_ok) { fprintf(f, "extra code 4: not built (%s)\n", g_ml_why); g_ml = 0; return 1; }
  static unsigned char c[sizeof MK_CODE], rb[sizeof MK_CODE]; memcpy(c, MK_CODE, XC4_LEN); uint32_t hi = (uint32_t)(g_va >> 32);
  for (uint32_t j = 0; j < (uint32_t)MK_NHIPATCH; j++) { uint32_t *w = (uint32_t *)c + MK_HIPATCH[j]; *w = (*w & 0xffff0000u) | (hi & 0xffffu); }
  if (upload(pid, g_va + XC4_OFF, c, XC4_LEN, f, "extra code 4") != 0 || kernel_proc_copyout(pid, g_va + XC4_OFF, rb, XC4_LEN) || memcmp(rb, c, XC4_LEN)) {
    int had = g_ml; g_ml_ok = 0; g_ml = 0; snprintf(g_ml_why, sizeof g_ml_why, "check failed"); fprintf(f, "extra code 4: check failed - meio_leve off%s\n", (had & ML_BLUR) ? "; the real list already used it: build cancelled" : ""); return !(had & ML_BLUR); }
  fprintf(f, "extra code 4: ok (%u bytes at %#x; %s)\n", (unsigned)XC4_LEN, XC4_OFF, g_ml_why);
  return 1;
}
