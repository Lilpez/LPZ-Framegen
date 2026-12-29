/* Copyright (C) 2026 LPZ - SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* (TEST81) EXI = EX + the world-icon pass (xrs/combo/cb_ic.comp) right after vg_sync_gmont; the XRS kind uses EXI (and the combo is built
 * on top of it). Its code goes right after EX's code. The capture images 15..21 are now written by that pass from the mid frame
 * (EXT[107] bit 1, only while capturing): the real-list copies read the game's buffers when the next frame already rewrites them
 * (vectors and the generated frame came out as garbage); only the boxcopy (half depth of N) stays in the real capture section.
 * If anything does not match, EXI = EX unchanged. */
#include "../lsfg/icon_k.h"
#include "../lsfg/lite_k.h"
#include "../lsfg/lite2_k.h"
#include "../lsfg/final_k.h"   /* (TEST90 WP1) kernels "2" of the XRS (tune leve2, final.h): code block XC3 */   /* (TEST86-LITE) mascara do combo + gdec por blocos (lista "Lite + XRS"), bloco de codigo proprio XC2 */
#include "../lsfg/final_k_1440.h"   /* (RC2) the same kernels "2" compiled for a 1440p / 1080p output (xrs/sizes/mkexsz.py) */
#include "../lsfg/final_k_1080.h"
#include "../lsfg/meio_k.h"   /* (RC25) meio.h */
/* (TEST81-LITE) extra code of the XRS pipes (icons, gmont variants, bench capture, XRS Lite): one block at XC_OFF */
#define XC_OFF 0xcf100u   /* (RC21f) was 0xd0000: 4 KiB more for the icon kernel (free space after the counter; checked by xc_ok and ic_build) */
#define XC_LT ((((uint32_t)sizeof IC_CODE) + 255u) & ~255u)          /* XRS Lite kernels inside the block */
#define XC_LEN (XC_LT + (uint32_t)sizeof LT_CODE)
static unsigned char g_xc[XC_LEN]; static uint32_t g_xc_hi[sizeof IC_HIPATCH / 4 + LT_NHIPATCH + 1], g_xc_nhi;
static struct lp_pipe EXI;
static int g_lite_on;   /* (TEST81-LITE) XRS Lite in the mid list of EXB (lite.h; lp_build_mid filters by it). (TEST86-LITE) bits: 1 Lite, 2 + XRS in the combo masks, 4 game camera (lt_cj) */
#define LT_K0 (EX_KW_N + 4)   /* first XRS Lite kernel in EXB */
#define LT2_K0 (LT_K0 + LT_NK)   /* (TEST86-LITE) first kernel of the "Lite + XRS" list (lite2_k.h) */
/* (TEST86-LITE) second extra code block: MH_OFF_DBL_TABLES (tables of the 4th-buffer double lists: only MihawkGen pipes with xpush use
 * them; the XRS pipes EXB/EXL never do). 128 KiB before the pass tables (off_tables 0x140000). */
#define XC2_OFF 0x120000u
#define XC2_LEN ((uint32_t)sizeof LT2_CODE)
#define LT_TEX 0x4C544558u   /* push[3] of the Lite passes that run one thread per game-vector texel (lp_emit trims the grid) */
static struct lp_kernel g_ick[EX_KW_N + 3]; static struct lp_pass g_icp[256];
static int g_ic_ok; static char g_ic_why[200]; static uint32_t g_ic_off; static int16_t g_ic_rext; static uint16_t g_ic_gkw;
/* kernels of EXI: EX's 0..EX_KW_N-1, then EX_KW_N = icons, +1 = gmont GATE_FULL (runs only with the LPZ counter/menu drawn),
 * +2 = gmont NOPV (same image without the counter/menu path, runs only when nothing is drawn: 22 cases byte-exact on the PC) */
static int ic_fail(const char *w) { EXI = *g_ex_src; g_ic_ok = 0; snprintf(g_ic_why, sizeof g_ic_why, "%s", w); return 0; }
/* (TEST82) fills the extra code block: TEST81-LITE declared g_xc but never copied IC_CODE/LT_CODE into it, so xc_upload sent
 * 176384 ZERO bytes to XC_OFF and every kernel there (icons, gmont full/lean, bench, Lite) pointed at zeros. With frame gen off
 * nothing ran them; turning it on ran gmont lean (zeros) in the mid list -> GPU fault -> the game died. */
static void xc_fill(void) {
  memset(g_xc, 0, sizeof g_xc); memcpy(g_xc, IC_CODE, sizeof IC_CODE); memcpy(g_xc + XC_LT, LT_CODE, sizeof LT_CODE);
  g_xc_nhi = 0;
  for (unsigned j = 0; j < sizeof IC_HIPATCH / 4; j++) g_xc_hi[g_xc_nhi++] = IC_HIPATCH[j];          /* word index inside g_xc */
  for (unsigned j = 0; j < LT_NHIPATCH; j++) g_xc_hi[g_xc_nhi++] = XC_LT / 4 + LT_HIPATCH[j];
}
static int ic_build(void) {
  EXI = *g_ex_src; g_ic_ok = 0;
  /* (RC2) smaller output: EXI = EXB = the XRS pipe of that size; the icons, the bench capture and the Lite (their kernels and
   * staging areas were made for the 4K pipe) stay off there. The kernels "2" (leve2/blur2) do run (final.h fn_plain). */
  if (g_ex_src != &EX) return ic_fail("only in 4K (smaller output: icons, bench and Lite off)");
  if (EX.nkernels != EX_KW_N || EX.npasses + 1 > 256) return ic_fail("XRS pipe changed (kernels/passes)");
  int igm = -1;
  for (uint32_t i = 0; i < EX.npasses; i++) { const struct lp_pass *p = &EX.passes[i];
    if (p->mode == 10 && p->nbind == 16 && !memcmp(p->type, "PTTTTTBBITTTBBBT", 16) && p->ref[8] == -4) igm = (int)i; }
  if (igm < 0) return ic_fail("vg_sync_gmont not found");
  const struct lp_pass *gm = &EX.passes[igm];
  if (gm->ref[1] != -1 || gm->ref[2] != -2 || gm->ref[3] != -20 || gm->ref[4] != -21 || gm->ref[5] != -22 || gm->ref[7] != -11) return ic_fail("vg_sync_gmont bindings changed");
  const int16_t r_ext = gm->ref[6], r_hudd = gm->ref[9];
  if (r_hudd < 0 || (uint32_t)r_hudd >= EX.nimages || EX.images[r_hudd].w != 240 || EX.images[r_hudd].h != 135) return ic_fail("vg_sync_hudd image changed");
  static const int16_t CAPI[6] = {15, 16, 17, 18, 19, 21};
  for (int j = 0; j < 6; j++) if (EX.cap_img[j == 5 ? 6 : j] != CAPI[j]) return ic_fail("capture images changed");
  /* (TEST81-LITE) the extra code no longer goes right after EX's code: [EX.code_len, 0x7fb00) ran over the marks (0x60000),
   * the constants (0x61000) and the stream lists (0x70000..0xb0000), which lsfg_upload writes AFTER the code (TEST81: the icon
   * kernel and gmont lean got overwritten). It now lives at XC_OFF (between the counter/Guard and the mid lists), in its own
   * buffer g_xc (icons + XRS Lite kernels), uploaded by xc_upload. */
  const uint32_t off = XC_OFF;
  if (XC_OFF + XC_LEN > MH_OFF_DBL || XC_OFF < EX.off_ui + 4096 + FONT_LEN) return ic_fail("no code space");
  memcpy(g_ick, EX.kernels, EX_KW_N * sizeof *g_ick); g_ick[EX_KW_N] = IC_KERNEL; g_ick[EX_KW_N].off += off; g_ic_off = off; g_ic_rext = r_ext; g_ic_gkw = EX_KW[gm->k];
  if (EX.kernels[gm->k].npush != GMG_KERNEL.npush || EX.kernels[gm->k].lx != GMG_KERNEL.lx) return ic_fail("gmont kernel changed");
  g_ick[EX_KW_N + 1] = GMG_KERNEL; g_ick[EX_KW_N + 1].off += off; g_ick[EX_KW_N + 2] = GMN_KERNEL; g_ick[EX_KW_N + 2].off += off;
  uint32_t n = 0; int ndrop = 0;
  for (uint32_t i = 0; i < EX.npasses; i++) { const struct lp_pass *p = &EX.passes[i];
    int drop = 0; if (p->cap && p->mode != 10 && p->nbind == 2 && p->type[1] == 'I') for (int j = 0; j < 6; j++) drop |= p->ref[1] == CAPI[j];
    if (drop) { ndrop++; continue; }
    g_icp[n++] = *p;
    if ((int)i == igm) { g_icp[n - 1].k = EX_KW_N + 1; g_icp[n] = *p; g_icp[n].k = EX_KW_N + 2; n++;   /* gmont: full (gated) + lean */
      struct lp_pass q; memset(&q, 0, sizeof q);
      static const int16_t R0[15] = {-1, -2, -20, -22, 0, 0, -11, -4, 15, 16, 17, 18, 19, 21, -21};
      q.k = EX_KW_N; q.mode = 10; q.nbind = 15; q.cap = 1; q.gx = 60; q.gy = 34; memcpy(q.type, "TTTTTBBIIIIIIIT", 15);
      memcpy(q.ref, R0, sizeof R0); q.ref[4] = r_hudd; q.ref[5] = r_ext; q.push[0] = 0xEEEE0001u; q.push[1] = 0xEEEE0002u;
      g_icp[n++] = q; } }
  if (ndrop != 6) return ic_fail("capture passes changed");
  EXI.kernels = g_ick; EXI.nkernels = EX_KW_N + 3; EXI.passes = g_icp; EXI.npasses = n;
  /* EXI.code/code_len/hipatch stay EX's: the extra block goes up separately (xc_upload) */
  xc_fill();
  g_ic_ok = 1; snprintf(g_ic_why, sizeof g_ic_why, "ok: full gmont only with counter/menu + light gmont (NOPV) without them; icons in pass %u after them (%u passes), extra code %u bytes at %#x (own, outside the lists)", (unsigned)igm + 2, n, (unsigned)XC_LEN, off);
  return 1;
}
/* (TEST81) EXB = EXI + the bench capture (xrs/combo/cb_bc.comp) as the last mid pass: the XRS kind uses EXB; the combo is built
 * from EXI (the staging areas below are the combo's own memory). /data/lpz/capturar_bancada -> K whole cycles (N, N+1, G, HUD,
 * vectors, depth, EXT) written LINEAR into 3 free areas of the pipe (one per cycle), read by the CPU after the GPU closes them. */
static const uint32_t BC_RG[3][2] = {{0x10000, 0x7c0000}, {0x1000000, 0x1650000}, {0x4670000, 0x4cb0000}};   /* = combo's CB_PERS[0], CB_FIX, CB_CAP */
static struct lp_pipe EXB;
static struct lp_kernel g_bck[EX_KW_N + 4 + LT_NK + LT2_NK + FN_NK + MK_NK];   /* (TEST90 WP1) + FN_NK */ static struct lp_pass g_bcp[256]; static struct lp_image g_bci[128];   /* (TEST81-LITE) + the XRS Lite kernels (lite.h) */
static int g_bc_ok, g_bc_img0; static char g_bc_why[160];
static int bc_fail(const char *w) { EXB = EXI; g_bc_ok = 0; snprintf(g_bc_why, sizeof g_bc_why, "%s", w); return 0; }
static int bc_build(void) {
  EXB = EXI; g_bc_ok = 0;
  if (!g_ic_ok) return bc_fail("no icon pipe");
  if (EXI.nimages + 3 > 128 || EXI.npasses + 1 > 256 || EXI.nkernels != EX_KW_N + 3) return bc_fail("XRS pipe changed");
  for (uint32_t i = 0; i < EXI.nimages; i++) { const struct lp_image *m = &EXI.images[i];
    if (!m->size || (i >= 1 && i <= 5) || (i >= 15 && i <= 22)) continue;   /* hosts with dead parts (as in the combo) and the capture area */
    for (int r = 0; r < 3; r++) if (m->off < BC_RG[r][1] && m->off + m->size > BC_RG[r][0]) return bc_fail("XRS pipe changed: free area taken"); }
  memcpy(g_bci, EXI.images, EXI.nimages * sizeof *g_bci); g_bc_img0 = (int)EXI.nimages;
  for (int r = 0; r < 3; r++) { struct lp_image m = {BC_RG[r][0], BC_RG[r][1] - BC_RG[r][0], BC_RG[r][1] - BC_RG[r][0], 1, 5, 0}; g_bci[g_bc_img0 + r] = m; }
  memcpy(g_bck, EXI.kernels, EXI.nkernels * sizeof *g_bck); g_bck[EX_KW_N + 3] = BC_KERNEL; g_bck[EX_KW_N + 3].off += g_ic_off;
  int last = -1; for (uint32_t i = 0; i < EXI.npasses; i++) if (EXI.passes[i].mode == 10) last = (int)i;
  if (last < 0) return bc_fail("no mid list");
  uint32_t n = 0;
  for (uint32_t i = 0; i < EXI.npasses; i++) { g_bcp[n++] = EXI.passes[i];
    if ((int)i == last) { struct lp_pass q; memset(&q, 0, sizeof q);
      static const int16_t R0[10] = {-1, -2, -4, -20, -21, -22, 0, 0, 0, 0};
      q.k = EX_KW_N + 3; q.mode = 10; q.nbind = 10; q.gx = 32; q.gy = 32; memcpy(q.type, "TTTTTTBBBB", 10); memcpy(q.ref, R0, sizeof R0);
      q.ref[6] = g_ic_rext; for (int r = 0; r < 3; r++) q.ref[7 + r] = (int16_t)(g_bc_img0 + r);
      g_bcp[n++] = q; } }
  EXB.kernels = g_bck; EXB.nkernels = EX_KW_N + 4; EXB.images = g_bci; EXB.nimages = EXI.nimages + 3; EXB.passes = g_bcp; EXB.npasses = n;
  g_bc_ok = 1; snprintf(g_bc_why, sizeof g_bc_why, "ok: last pass of the middle (%u passes), 3 free areas of %u/%u/%u KiB", n,
                        (BC_RG[0][1] - BC_RG[0][0]) >> 10, (BC_RG[1][1] - BC_RG[1][0]) >> 10, (BC_RG[2][1] - BC_RG[2][0]) >> 10);
  return 1;
}
