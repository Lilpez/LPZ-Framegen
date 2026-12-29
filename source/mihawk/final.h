/* Copyright (C) 2026 LPZ - SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* (TEST90 WP1) tune "leve2": cheaper versions of passes of the standard XRS mid list (lite 0), same image.
 *  - gdec2 (xrs/final/gdec2.comp): vg_sync_gdec with the texture reads of its searches issued together; same decisions.
 *  - lap2  (xrs/final/lap2.comp):  vg_sync_lap with one thread per pixel (16x16 groups, block decision in shared memory).
 *  - vg_ext dispatch: only the groups that measure something (ceil(EW/32) x ceil(EH/32); the kernel already returns in the others).
 * All three are byte-exact on the PC bench (22 + 32 cases, scratchpad final/WP1.md). Nothing new in memory: the kernels "2" go up as
 * their own code block XC3 (0x128000, after XC2 = the Lite's block 2, before the pass tables at 0x140000; MH_OFF_DBL_TABLES is only
 * used by MihawkGen pipes with xpush). The passes and the tables do not change: lp_build_mid only swaps the kernel (same bindings,
 * same user SGPRs) or the dispatch of the pass. leve2 0 = the TEST86 mid list word for word. The switch goes through the existing
 * 3-step mid-list rebuild (tune_tick), like "lite". The combo (EXL) and the Lite lists never use them.
 * leve2: 0 = off; 1 = everything (default); >= 2 = mask: 2 gdec2, 4 lap2 (+ lwa2 + lwb2), 8 vg_ext dispatch, 16 cam2. EXT word 114 =
 * mask in use (log/bench only; no kernel reads it).
 *
 * (TEST90 WP2) tune "sombra2" = EXT word 113 (float, live, no list switch): 0 = off (the kernels "2" give the TEST86 image byte for
 * byte), 1 = A + B (default), 2 = only A, 3 = only B.
 *  A (gdec2): the car vector of the 31h rule only comes from a point nearer than the block (bridge / own-car ghost). Needs bit 2.
 *  B (lwa2 + lwb2 + lap2): the light follows whoever casts the shadow (own car and NPCs over moving ground). Needs bit 4 and the
 *    camera of the frame from cam2 (bit 16; xrs/final/cam2.comp), which takes the pass of rg_cam only while the rigid detector is
 *    off (memvet 0 and camada 0: rg_cam does nothing there). With the detector on rg_cam stays and B is not available.
 * The injector writes the EFFECTIVE value (what the mid list in use can do) and logs it; EXT words 115..124 belong to cam2
 * (camera q[6], f, valid, points within 2 px, points used); (TEST90-FINAL) 125 = camera still with hysteresis (gdec2's A),
 * 126 = weight ramp of B (lwa2). lwa2/lwb2 use the free channels of images 69/70 (g, b, a).
 * SCALAR CACHE RULE: the full barrier between mid passes (RELEASE_MEM, gcr 0x30c) does not invalidate K$; only the start of the
 * mid list does (lsfg_build.h). gdec2/lwa2/lap2 read EXT 113..127 with s_load after cam2 (pass 51) wrote them, which is right
 * only because no pass before pass 51 reads that 64-byte line with s_load (cam2 writes EXT, so its own loads are vector loads).
 * A future kernel reading EXT 112..127 before pass 51 needs an ACQUIRE_MEM with GLK_INV after cam2's pass. */
#define XC3_OFF 0x128000u
static float tune_num(const char *key, float def);   /* main.c */
/* (RC2) the kernels "2" of this output size (final_k.h, final_k_1440.h, final_k_1080.h: same order, same bindings) */
#define FN_SELX(x) (lp_out_1440() ? FN1440_##x : lp_out_1080() ? FN1080_##x : FN_##x)
#define FNK FN_SELX(KERNELS)
#define XC3_MAX3(a, b, c) ((a) > (b) ? ((a) > (c) ? (a) : (c)) : ((b) > (c) ? (b) : (c)))
#define XC3_MAX XC3_MAX3(sizeof FN_CODE, sizeof FN1440_CODE, sizeof FN1080_CODE)
#define XC3_LEN ((uint32_t)(lp_out_1440() ? sizeof FN1440_CODE : lp_out_1080() ? sizeof FN1080_CODE : sizeof FN_CODE))
#define FK0 (LT2_K0 + LT2_NK)   /* first kernel "2" in EXB (after the Lite's) */
enum { LV2_GDEC = 2, LV2_LAP = 4, LV2_EXT = 8, LV2_CAM = 16, LV2_ALL = 2 | 4 | 8 | 16 };
static int g_fn_ok, g_fn_kgdec = -1, g_fn_klap = -1, g_fn_klwa = -1, g_fn_klwb = -1, g_fn_kcam = -1; static char g_fn_why[240];
static int ml_build(void);   /* (RC25) meio.h */
static int ml_k(const struct lp_pass *p);
static int ml_upload(pid_t pid, FILE *f);
static int fn_fail(const char *w) { g_fn_ok = 0; snprintf(g_fn_why, sizeof g_fn_why, "%s", w); return 0; }
/* (TEST92-BLUR2) tune "blur2" (xrs/final/mbl2.glsl): the same motion blur with the same mask on BOTH presented frames.
 *  - generated frame: the mid list's vg_sync_mbl pass runs mbl2 (same bindings, same table): vg_sync_mbl + the blur2 object
 *    blur in place of its part 1 (EXT[43] 'desfoque'); the corrective part (EXT[46]) is unchanged.
 *  - real frame: the frame the display shows is the GAME'S OWN BUFFER (-2, flipped by the blob before the mid list runs);
 *    no separate copy exists and none fits in the 94 MiB (a 4K RGBA8 copy is 31.6 MiB). mbl2r is one extra pass appended
 *    at the end of EXB (mode 2 = the real list, which in XRS Sync runs AFTER the mid list of the same frame), so it writes
 *    the game buffer after every pass that reads it as N+1 (the mid list, vg_sync_rsv, reccol). The NEXT mid list reads
 *    that buffer as N (-1): with bit 2 on, its N is the blurred one (only where the mask was on). blur2m without 2 keeps
 *    every interpolation input clean.
 *  The pass and the swap exist only when blur2 > 0 and leve2 > 0 in tune.txt at the start (b2_build, once, like XC3);
 *  with blur2 0 at the start the lists are TEST90's word for word. Live: EXT[96] = effective strength (float 0..8),
 *  EXT[97] = mask (1 generated, 2 real, 4 shadow band); the kernels return at once with EXT[96] = 0. */
#define B2_EXT 96
static int g_cg_hold; static uint32_t g_cg_dir, g_cg_t0;
#define G2_EXT 200           /* (RC6) grade2 */
static int g_grade2, g_prota, g_prota_np = -1;   /* (RC9) g_prota_np: player boxes found in the last pass (prota_log) */
static int g_b2_on, g_b2_emit, g_fn_kmbl = -1; static char g_b2_why[160];
static void b2_build(void) {
  g_b2_on = 0; g_fn_kmbl = -1;
  for (uint32_t i = 0; i < EXB.npasses; i++) { const struct lp_pass *p = &EXB.passes[i];
    if (p->mode == 10 && p->k < EX_KW_N && p->nbind == 6 && !memcmp(p->type, "TTBBIT", 6) && p->ref[0] == -20 && p->ref[1] == -22 && p->ref[3] == -11 && p->ref[4] == -4) {
      if (g_fn_kmbl >= 0) { snprintf(g_b2_why, sizeof g_b2_why, "two vg_sync_mbl"); g_fn_kmbl = -1; return; } g_fn_kmbl = p->k; } }
  if (g_fn_kmbl < 0) { snprintf(g_b2_why, sizeof g_b2_why, "vg_sync_mbl not found"); return; }
  for (uint32_t i = 0; i < EXB.npasses; i++) if (EXB.passes[i].k == g_fn_kmbl && (EXB.passes[i].mode != 10 || EXB.passes[i].nbind != 6)) { snprintf(g_b2_why, sizeof g_b2_why, "vg_sync_mbl kernel in another pass"); g_fn_kmbl = -1; return; }
  { const struct lp_kernel *o = &EXB.kernels[g_fn_kmbl], *n = &FNK[FK_MBL2], *r = &FNK[FK_MBL2R];
    if (o->npush != n->npush || ((o->rsrc2 >> 1) & 31) != ((n->rsrc2 >> 1) & 31) || o->lx != n->lx || o->ly != n->ly || r->npush != 2 || ((r->rsrc2 >> 1) & 31) != ((n->rsrc2 >> 1) & 31) || r->lx * r->ly > 256) {
      snprintf(g_b2_why, sizeof g_b2_why, "mbl2 does not match vg_sync_mbl"); g_fn_kmbl = -1; return; } }
  if (tune_num("leve2", 1.0f) < 0.5f) { snprintf(g_b2_why, sizeof g_b2_why, "off at game start (leve2 0 in tune.txt): TEST90 lists"); return; }   /* (RC9) blur2 0 at the start no longer leaves it out: XRS Smoothing turned On later did nothing until a restart (EXT 96 = 0 keeps the old image) */
  if (EXB.npasses + 1 > 256) { snprintf(g_b2_why, sizeof g_b2_why, "too many passes"); return; }
  const struct lp_pass *m = 0; for (uint32_t i = 0; i < EXB.npasses; i++) if (EXB.passes[i].k == g_fn_kmbl) { m = &EXB.passes[i]; break; }
  struct lp_pass q = *m;   /* vg_sync_mbl's pass without the decb binding, on the game buffer, in the real list */
  q.k = (uint8_t)(FK0 + FK_MBL2R); q.mode = 2; q.cap = 0; q.nbind = 5; memset(q.type, 0, sizeof q.type); memcpy(q.type, "TTBBI", 5);
  memset(q.ref, 0, sizeof q.ref); q.ref[0] = -20; q.ref[1] = -22; q.ref[2] = m->ref[2]; q.ref[3] = -11; q.ref[4] = -2;
  g_bcp[EXB.npasses] = q; EXB.npasses++;
  g_b2_on = 1; snprintf(g_b2_why, sizeof g_b2_why, "ok: middle k%d -> k%d (mbl2), real: pass %u k%d (mbl2r) at the end of the real list, EXT %d/%d", g_fn_kmbl, FK0 + FK_MBL2, EXB.npasses - 1, FK0 + FK_MBL2R, B2_EXT, B2_EXT + 1);
}
static int g_fn_send = -1;   /* lsfg_upload: XC3 will be sent (leve2 > 0 at the start), decided once before the lists are built */
/* lsfg_upload (upload = 1, before building the lists) / lsfg_rebuild (0): may the real list carry mbl2r? Only with XC3 in memory. */
static void b2_prep(int upload) {
  if (upload) g_fn_send = tune_num("leve2", 1.0f) >= 0.5f;
  g_b2_emit = g_b2_on && g_fn_ok && g_lp == &EXB && (!upload || g_fn_send);
}
static int fn_is_mbl(const struct lp_pass *p) { return g_lp == &EXB && g_b2_on && g_fn_kmbl >= 0 && p->k == g_fn_kmbl; }   /* (RC22) */
/* effective strength: 0 when the mid list in use has no mbl2 (leve2 0 live, Lite) or the pass is not in the real list */
static float b2_eff(void) {
  float v = tune_num("blur2", 4.0f); if (!(v > 0.0f)) v = 0.0f; if (v > 8.0f) v = 8.0f;
  if (!g_b2_emit || !g_fn_ok || g_lp != &EXB || g_lite_on || !g_leve2) v = 0.0f;
  return v;
}
/* EXT 96/97 (from s2_write: at the start, at every mid-list switch and in tune_tick); one log line per change */
static int g_cb_guard;   /* (RC12) combo.h: the Guard runs inside the combo (tentative definition, the same object) */
static void b2_write(pid_t pid, FILE *f, int t, int ei) {
  static float prev = -1.0f; static int prevm = -1;
  float v = g_cg_hold ? 0.0f : b2_eff(), m0 = tune_num("blur2m", 7.0f); uint32_t m = m0 >= 0.0f && m0 < 255.5f ? (uint32_t)(m0 + 0.5f) & 7u : 7u;
  kernel_proc_copyin(pid, &v, lp_img_addr(ei) + B2_EXT * 4, 4); kernel_proc_copyin(pid, &m, lp_img_addr(ei) + (B2_EXT + 1) * 4, 4);
  { /* (RC6) tune grade2: block decisions (gdec/gdec2) on a 2x coarser grid, EXT[130]; 0 = as before. Only the 1080/1440 kernels read it */
    static int pg = -1; uint32_t g = tune_num("grade2", 0.0f) >= 0.5f ? 1u : 0u; g_grade2 = (int)g;
    kernel_proc_copyin(pid, &g, lp_img_addr(ei) + G2_EXT * 4, 4);
    { /* (RC8; RC9 4K too) tune blur_prota (EXT[215]): default 1 = the player's box gets no car blur (rg_comp) */
      static int pp = -1; uint32_t bp = tune_num("prota", tune_num("blur_prota", 1.0f)) >= 0.5f ? 1u : 0u;   /* (RC9) "prota": every lens; "blur_prota" = old name */ g_prota = (int)bp;
      kernel_proc_copyin(pid, &bp, lp_img_addr(ei) + 215 * 4, 4);
      { /* (RC8) tune mistura (EXT[216], float 0..1, live): blend of N and N+1 instead of the real N+1 where the middle is unsure
         * (native kernels only: the 4K generator chain cannot be rebuilt) */
        static float pm = -1; float mi = tune_num("mistura", 0.0f); if (!(mi > 0.0f)) mi = 0.0f; if (mi > 1.0f) mi = 1.0f;
        static int cbt = -1; int incb = g_lp == &EXL; if (incb != cbt) { cbt = incb; if (incb) fprintf(f, "t=%d blend: off in the combo (the flow already covers the unsafe part); border too\n", t); }
        if (incb) mi = 0.0f;   /* (RC12) in the combo the flow already covers the unsure areas: mistura off */
        kernel_proc_copyin(pid, &mi, lp_img_addr(ei) + 216 * 4, 4);
        if (mi != pm) { pm = mi; fprintf(f, "t=%d mistura=%.2f%s\n", t, mi, mi > 0 ? " (unsafe = N and N+1 blended)" : " (as before)"); }
        /* (RC12) tune mist_cor (EXT[230], default 1, live): a full-screen colour change between N and N+1 (game filters) -> that generated
         * frame is the real N+1 (vg_sync_gmont), instead of per-pixel noise and a broken character */
        /* RC12-TESTE: the gmont/Guard versions went over the register budget (80 -> 144 VGPR, Guard 64 -> 96): kernels unchanged,
         * EXT[230] stays 0 (free word) until a cheap version (flag computed once per frame) exists. */
        static int pmc = -1; uint32_t mc = 0; int mw = tune_num("mist_cor", 1.0f) >= 0.5f;
        kernel_proc_copyin(pid, &mc, lp_img_addr(ei) + 230 * 4, 4);
        if (mw != pmc) { pmc = mw; if (mw) fprintf(f, "t=%d mist_cor: no effect in this build yet (next version)\n", t); } }
      { /* (RC9) tune combo_m (EXT[221] = 0xC0 << 24 | bits, live): parts of the combo mask that may take XRS (cb_a/cb_f1): 1 character,
         * 2 own car body, 4 ghost fix, 8 still-by-colour, 16 HUD, 32 own car with its ground band (old). Default 21 = character + ghost fix + HUD
         * (no own car: driving is pure Lossless territory; 0 = pure Lossless everywhere). Every 30 s: % of the screen from XRS per part (cb_f2). */
        static int pc = -1; int cm = (int)(tune_num("combo_m", 0.0f) + 0.5f) & 63;   /* (RC12) default 0: XRS only in the fixed HUD zones (combo_hud), the rest from the flow (the RC9 behaviour) */
        /* (RC9) tune combo_hud (default 1): fixed HUD zones from XRS (bit 64), the HUD-layer bit (16: it held the world icons on XRS) off */
        int ch = tune_num("combo_hud", g_cb_guard == 1 ? 0.0f : 1.0f) >= 0.5f;   /* (RC12) with the Guard in the combo its lsg_hud makes the HUD zones (real N+1): XRS zones off by default */ if (ch) cm = (cm & ~16) | 64;
        static int ch_told; if (!ch_told && ch) { ch_told = 1; fprintf(f, "t=%d combo_hud: fixed HUD zones = 13.1%% of the screen (XRS), rest from the flow\n", t); }
        uint32_t cw = 0xC0000000u | (uint32_t)cm;
        kernel_proc_copyin(pid, &cw, lp_img_addr(ei) + 221 * 4, 4);
        { static int tc = -1, armed; uint32_t z[6]; static const uint32_t zz[6];
          /* (RC10) the words 222..227 are not cleared when the combo list starts (stale/garbage frame count seen in the log): zero them
           * when the combo becomes active, report only after a full 30 s window, and only a plausible frame count (<= 120 fps x 60 s) */
          if (g_lp != &EXL) armed = 0;
          else if (!armed) { armed = 1; tc = t; kernel_proc_copyin(pid, zz, lp_img_addr(ei) + 222 * 4, sizeof zz); }
          else if (t - tc >= 30 && !kernel_proc_copyout(pid, lp_img_addr(ei) + 222 * 4, z, sizeof z)) { tc = t;
            kernel_proc_copyin(pid, zz, lp_img_addr(ei) + 222 * 4, sizeof zz);
            if (z[5] > 7200u) fprintf(f, "t=%d combo: invalid frame counter (%u), line dropped\n", t, z[5]);
            else if (z[5]) { float d = 100.0f / ((float)z[5] * 960.0f * 540.0f);
              fprintf(f, "t=%d combo: XRS in %.2f%% of the screen (character %.2f, own car %.2f, ghost %.2f, HUD %.2f, still %.2f) in %u frames, combo_m=%d\n", t,
                d * (float)(z[0] + z[1] + z[2] + z[3] + z[4]), d * z[0], d * z[1], d * z[2], d * z[3], d * z[4], z[5], cm); } } }
        if (cm != pc) { pc = cm; fprintf(f, "t=%d combo_m=%d (XRS in the combo:%s%s%s%s%s%s)\n", t, cm, cm & 1 ? " character" : "", cm & 2 ? " own car" : "", cm & 4 ? " ghost" : "", cm & 8 ? " still by color" : "", cm & 16 ? " HUD" : "", cm & 32 ? " strip of the car's ground (old)" : ""); } }
      { /* (RC9) tune borda (EXT[217], float 0..1, live, default 0): blur along the motion near the screen edges at speed (mbl2/mbl2r) */
        static float pb = -1; float bd = tune_num("borda", 0.0f); if (!(bd > 0.0f)) bd = 0.0f; if (bd > 1.0f) bd = 1.0f;
        if (g_lp == &EXL) bd = 0.0f;   /* (RC12) borda blurs the presented frames along the GAME vectors, flow pixels included: off in the combo */
        kernel_proc_copyin(pid, &bd, lp_img_addr(ei) + 217 * 4, 4);
        if (bd != pb) { pb = bd; fprintf(f, "t=%d borda=%.2f%s\n", t, bd, bd > 0 ? " (screen edges at high speed with motion blur)" : " (as before)"); } }
      if ((int)bp != pp) { pp = (int)bp; fprintf(f, "t=%d prota=%u%s\n", t, bp, bp ? " (character/own car: no lens inside the box)" : " (as before)"); } }
    if ((int)g != pg) { pg = (int)g; fprintf(f, "t=%d grade2=%u%s\n", t, g, !g ? " (decision per block, as before)" : lp_out_1080() || lp_out_1440() ? " (decision on the 2x grid, 1/4 of the blocks)" : " - grade2: no effect in this mode (4K)"); } }
  if (v != prev || (int)m != prevm) { prev = v; prevm = (int)m;
    fprintf(f, "t=%d blur2=%.0f mask=%d (%s%s%s%s)%s\n", t, v, (int)m, m & 1u ? "generated " : "", m & 2u ? "real " : "", m & 4u ? "shadow" : "", m ? "" : "nothing",
            v > 0.0f || tune_num("blur2", 4.0f) < 0.5f ? "" : !g_b2_on ? " - without the pass (blur2 0 or leve2 0 at game start)" : " - off: middle list without mbl2 (leve2 0 or Lite)"); }
}
/* lp_build_stream: the real-frame pass goes into a list only when block XC3 is (or will be, fn_upload) in memory */
static int fn_skip_pass(const struct lp_pass *p) { return g_lp == &EXB && p->k == FK0 + FK_MBL2R && !g_b2_emit; }
/* (RC2) smaller output: EXB is the plain XRS pipe of that size (no icons/bench/Lite). Same kernel numbering as at 4K: EX's kernels,
 * then unused slots up to FK0 (icons, gmont full/lean, bench, Lite: never in a pass here), then the kernels "2" at FK0; the passes
 * are copied to g_bcp so b2_build can append mbl2r as at 4K. */
static int fn_plain(void) {
  if (g_ex_src == &EX || EXB.kernels != g_ex_src->kernels || EXB.nkernels != EX_KW_N || EXB.npasses + 1 > 256 || FK0 + FN_NK > (int)(sizeof g_bck / sizeof *g_bck)) return 0;
  memcpy(g_bck, EXB.kernels, EX_KW_N * sizeof *g_bck);
  for (int k = EX_KW_N; k < FK0; k++) g_bck[k] = EXB.kernels[0];
  memcpy(g_bcp, EXB.passes, EXB.npasses * sizeof *g_bcp);
  EXB.kernels = g_bck; EXB.passes = g_bcp; EXB.nkernels = FK0;
  return 1;
}
/* after lt_build: appends the kernels "2" to EXB (the Lite's kernels end at FK0) */
static int fn_build(void) {
  g_fn_ok = 0; g_fn_kgdec = g_fn_klap = g_fn_klwa = g_fn_klwb = g_fn_kcam = -1; int iw = -1, im = -1;
  if (g_ex_src != &EX && !fn_plain()) return fn_fail("smaller output: unexpected XRS pipe");
  if ((g_ex_src == &EX && !g_lt_ok) || EXB.nkernels != FK0) return fn_fail("no XRS pipe with Lite built in");
  for (uint32_t i = 0; i < EXB.npasses; i++) { const struct lp_pass *p = &EXB.passes[i]; if (p->mode != 10 || p->k >= EX_KW_N) continue;
    if (p->nbind == 16 && !memcmp(p->type, "PTTTTTBBITTTBBBI", 16)) { if (g_fn_kgdec >= 0 && g_fn_kgdec != p->k) return fn_fail("two gdec"); g_fn_kgdec = p->k; }
    if (p->nbind == 13 && !memcmp(p->type, "PTTTBBITTTTTT", 13) && p->gx == (g_out_w + 31) / 32 && p->gy == (g_out_h + 31) / 32) {   /* lap2 covers the output (RC2: any size; 120x68 at 4K) */ if (g_fn_klap >= 0 && g_fn_klap != p->k) return fn_fail("two lap"); g_fn_klap = p->k; iw = p->ref[1]; }
    if (p->nbind == 5 && !memcmp(p->type, "TTTBB", 5) && p->gx == 1 && p->gy == 1) { if (g_fn_kcam >= 0 && g_fn_kcam != p->k) return fn_fail("two rg_cam"); g_fn_kcam = p->k; } }
  if (g_fn_kgdec < 0 || g_fn_klap < 0) return fn_fail("gdec/lap not found");
  /* (WP2) lwb = the pass that writes lap's weight image, lwa = the pass that writes lwb's input */
  for (uint32_t i = 0; i < EXB.npasses; i++) { const struct lp_pass *p = &EXB.passes[i]; if (p->mode != 10 || p->k >= EX_KW_N) continue;
    if (p->nbind == 3 && !memcmp(p->type, "TBI", 3) && p->ref[2] == iw) { if (g_fn_klwb >= 0 && g_fn_klwb != p->k) return fn_fail("two lwb"); g_fn_klwb = p->k; im = p->ref[0]; } }
  for (uint32_t i = 0; i < EXB.npasses; i++) { const struct lp_pass *p = &EXB.passes[i]; if (p->mode != 10 || p->k >= EX_KW_N) continue;
    if (p->nbind == 7 && !memcmp(p->type, "PTTTBBI", 7) && g_fn_klwb >= 0 && p->ref[6] == im) { if (g_fn_klwa >= 0 && g_fn_klwa != p->k) return fn_fail("two lwa"); g_fn_klwa = p->k; } }
  if (g_fn_klwa < 0 || g_fn_klwb < 0 || g_fn_kcam < 0) return fn_fail("lwa/lwb/rg_cam not found");
  for (uint32_t i = 0; i < EXB.npasses; i++) { const struct lp_pass *p = &EXB.passes[i];   /* each of these kernels in one kind of pass only */
    if (p->k == g_fn_klwa && (p->nbind != 7 || memcmp(p->type, "PTTTBBI", 7))) return fn_fail("lwa kernel in another pass");
    if (p->k == g_fn_klwb && (p->nbind != 3 || memcmp(p->type, "TBI", 3))) return fn_fail("lwb kernel in another pass");
    if (p->k == g_fn_kcam && (p->nbind != 5 || memcmp(p->type, "TTTBB", 5))) return fn_fail("rg_cam kernel in another pass"); }
  { static const int ko[3] = {FK_LWA2, FK_LWB2, FK_CAM2}; const int kk[3] = {g_fn_klwa, g_fn_klwb, g_fn_kcam};
    for (int j = 0; j < 3; j++) { const struct lp_kernel *o = &EXB.kernels[kk[j]], *n = &FNK[ko[j]];
      if (o->npush != n->npush || ((o->rsrc2 >> 1) & 31) != ((n->rsrc2 >> 1) & 31) || n->lx * n->ly > 256 || (j < 2 && (o->lx != n->lx || o->ly != n->ly))) return fn_fail("lwa2/lwb2/cam2 do not match the originals"); } }
  const struct lp_kernel *a = &EXB.kernels[g_fn_kgdec], *b = &FNK[FK_GDEC2], *c = &EXB.kernels[g_fn_klap], *d = &FNK[FK_LAP2];
  if (a->npush != b->npush || ((a->rsrc2 >> 1) & 31) != ((b->rsrc2 >> 1) & 31) || a->lx != 8 || a->ly != 8 || b->lx != 8 || b->ly != 8) return fn_fail("gdec2 does not match gdec");
  if (c->npush != d->npush || ((c->rsrc2 >> 1) & 31) != ((d->rsrc2 >> 1) & 31) || c->lx != 8 || c->ly != 8 || d->lx != 16 || d->ly != 16) return fn_fail("lap2 does not match lap");
  if (XC3_OFF < XC2_OFF + XC2_LEN || XC3_OFF + XC3_LEN > EXB.off_tables) return fn_fail("no room for block 3");
  for (int k = 0; k < FN_NK; k++) { g_bck[FK0 + k] = FNK[k]; g_bck[FK0 + k].off += XC3_OFF; }
  EXB.nkernels = FK0 + FN_NK;
  g_fn_ok = 1; snprintf(g_fn_why, sizeof g_fn_why, "ok%s: gdec2 (k%d -> k%d), lap2 (k%d -> k%d), cam2 (k%d -> k%d), lwa2 (k%d -> k%d), lwb2 (k%d -> k%d), code %u bytes at %#x",
    g_ex_src == &EX ? "" : lp_out_1440() ? " (1440p)" : " (1080p)", g_fn_kgdec, FK0 + FK_GDEC2, g_fn_klap, FK0 + FK_LAP2, g_fn_kcam, FK0 + FK_CAM2, g_fn_klwa, FK0 + FK_LWA2, g_fn_klwb, FK0 + FK_LWB2, (unsigned)XC3_LEN, XC3_OFF);
  b2_build();
  ml_build();   /* (RC25) */
  return 1;
}
/* the pass lp_build_mid emits: the same pass, or a copy with the kernel "2" (same bindings -> same table) */
static const struct lp_pass *fn_sub(const struct lp_pass *p, struct lp_pass *q) {
  g_fn_ext32 = 0;
  if (!g_fn_ok || g_lp != &EXB || g_lite_on || !g_leve2 || p->mode != 10) return p;
  { int mk = ml_k(p); if (mk >= 0) { *q = *p; q->k = (uint8_t)(FK0 + FN_NK + mk); return q; } }   /* (RC25) meio_leve: same bindings, same dispatch */
  if ((g_leve2 & LV2_GDEC) && p->k == g_fn_kgdec) { *q = *p; q->k = (uint8_t)(FK0 + FK_GDEC2); return q; }
  if ((g_leve2 & LV2_LAP) && p->k == g_fn_klap) { *q = *p; q->k = (uint8_t)(FK0 + FK_LAP2); q->gx = (g_out_w + 15) / 16; q->gy = (g_out_h + 15) / 16; return q; }   /* one thread per pixel of the output (240x135 at 4K) */
  if ((g_leve2 & LV2_LAP) && p->k == g_fn_klwa) { *q = *p; q->k = (uint8_t)(FK0 + FK_LWA2); return q; }   /* (WP2) lap2's pair: weight + caster vector */
  if ((g_leve2 & LV2_LAP) && p->k == g_fn_klwb) { *q = *p; q->k = (uint8_t)(FK0 + FK_LWB2); return q; }
  if ((g_leve2 & LV2_CAM) && p->k == g_fn_kcam) { *q = *p; q->k = (uint8_t)(FK0 + FK_CAM2); return q; }   /* (WP2) camera for sombra2 B (leve2_want: only with the detector off) */
  if (g_b2_on && p->k == g_fn_kmbl) { *q = *p; q->k = (uint8_t)(FK0 + FK_MBL2); return q; }   /* (TEST92-BLUR2) vg_sync_mbl + blur2 (same bindings) */
  if ((g_leve2 & LV2_EXT) && p->k == 1) g_fn_ext32 = 1;   /* lp_emit: vg_ext with ceil(EW/32) x ceil(EH/32) groups */
  return p;
}
static const char *fn_name(uint32_t k) { return k == FK0 + FK_MBL2R ? "mbl2" : k >= FK0 && k < FK0 + FN_NK ? FN_NAMES[k - FK0] : k >= FK0 + FN_NK && k < FK0 + FN_NK + MK_NK ? MK_NAMES[k - FK0 - FN_NK] : 0; }   /* (TEST92) both blur2 passes log as mbl2 */
/* the kernel the mid list really runs for pass i (profile log) */
static uint32_t fn_k_of(const struct lp_pass *p) { struct lp_pass q; const struct lp_pass *r = fn_sub(p, &q); g_fn_ext32 = 0; return r->k; }
/* code block 3, after xc_upload (same pattern: patch, upload, read back). A failure only turns leve2 off. */
static int fn_upload(pid_t pid, FILE *f) {
  if (!g_fn_ok) { fprintf(f, "extra code 3: not built (%s)\n", g_fn_why); return 1; }
  /* (TEST90-FINAL) leve2 0 at start = the TEST86 to the byte, memory included: block XC3 is not written (its area is only proven
   * free on the host). leve2 stays off until the next session. */
  int send = g_fn_send >= 0 ? g_fn_send : tune_num("leve2", 1.0f) >= 0.5f; g_fn_send = -1;   /* (TEST92) the decision b2_prep took before the lists were built */
  if (!send) { g_fn_ok = 0; snprintf(g_fn_why, sizeof g_fn_why, "leve2 0 at game start"); fprintf(f, "extra code 3: not sent (leve2 0 at game start = TEST86; to turn it on, set leve2 1 and open the game again)\n"); return 1; }
  static unsigned char c[XC3_MAX], rb[XC3_MAX]; memcpy(c, FN_SELX(CODE), XC3_LEN); uint32_t hi = (uint32_t)(g_va >> 32);
  for (uint32_t j = 0; j < (uint32_t)FN_SELX(NHIPATCH); j++) { uint32_t *w = (uint32_t *)c + FN_SELX(HIPATCH)[j]; *w = (*w & 0xffff0000u) | (hi & 0xffffu); }
  for (int k = 0; k < FN_NK; k++) { const uint32_t *w = (const uint32_t *)(c + FNK[k].off); int z = 1; for (int q = 0; q < 8; q++) if (w[q]) z = 0;
    if (z || FNK[k].off + 64 > XC3_LEN) { g_fn_ok = 0; fprintf(f, "extra code 3: kernel %d without code - leve2 off%s\n", k, g_b2_emit ? "; the real list already has mbl2r: build cancelled" : ""); return !g_b2_emit; } }
  if (upload(pid, g_va + XC3_OFF, c, XC3_LEN, f, "extra code 3") != 0 || kernel_proc_copyout(pid, g_va + XC3_OFF, rb, XC3_LEN) || memcmp(rb, c, XC3_LEN)) {
    g_fn_ok = 0; fprintf(f, "extra code 3: check failed - leve2 off%s\n", g_b2_emit ? "; the real list already has mbl2r: build cancelled" : ""); return !g_b2_emit; }
  fprintf(f, "extra code 3: ok (%u bytes at %#x; %s)\n", (unsigned)XC3_LEN, XC3_OFF, g_fn_why);
  return ml_upload(pid, f);   /* (RC25) */
}
/* (TEST90 WP2) sombra2: what the mid list in use can do. A needs gdec2; B needs lap2 (+ lwa2/lwb2) and cam2. */
static int s2_eff(void) {
  int v = (int)(tune_num("sombra2", 1.0f) + 0.5f); if (v < 0 || v > 3) v = 0;
  int a = (v == 1 || v == 2) && (g_leve2 & LV2_GDEC), b = (v == 1 || v == 3) && (g_leve2 & LV2_LAP) && (g_leve2 & LV2_CAM);
  if (!g_fn_ok || g_lp != &EXB || g_lite_on) a = b = 0;
  return a && b ? 1 : a ? 2 : b ? 3 : 0;
}
/* EXT 113 = effective sombra2 (float). list = 1: called with no mid list running, before the new one goes up: also clears cam2's
 * "valid" word (EXT 122), its still state and B ramp (125, 126) and cb_ic's hysteresis bits (128..191), so a new list never starts
 * from an old camera or old icon state. */
/* (RC18 carga_auto) Adaptive load (menu, config carga_auto; main.c carga_tick): g_cg_hold = Car shadows B and XRS Smoothing paused
 * (EXT 113 and 96 written as 0: lwa2/lwb2/cam2 and mbl2r leave early, mbl2 back to vg_sync_mbl); g_cg_dir/g_cg_t0 = EXT 35/34, the
 * 0.5 s fade read by lwa2 and mbl2 (lpz_cg). All 0 = the path as before. */
/* (RC21) texto_fix 2 counters, once per second: cb_ic texto2 counts per generated frame with a world prompt (EXT 232 frame stamp,
 * 233 frames, 234 applied, 235 few samples, 236 high error, 237 ambiguous, 238 d = 0 or > 64, 239/240 sum of d, 241 sum of the error x1000).
 * Read and zeroed here; one log line only when a prompt was seen. */
static void txf_tick(pid_t pid, FILE *f, int t) {
  float tf = tune_num("texto_fix", 1.0f); if (!g_lp || tf < 0.5f) return;   /* (RC21d) mode 1 counts the small world icons (d up to 128) */
  uint32_t a[9] = {0}; static const uint32_t z[9] = {0};
  for (uint32_t i = 0; i < g_lp->nimages; i++) if (g_lp->images[i].w == 64 && g_lp->images[i].h == 1 && g_lp->images[i].fmt == 22) {
    uint32_t c[9]; if (kernel_proc_copyout(pid, lp_img_addr((int)i) + 233 * 4, c, sizeof c)) continue;
    if (c[0] == 0) continue; kernel_proc_copyin(pid, z, lp_img_addr((int)i) + 233 * 4, sizeof z);
    for (int k = 0; k < 9; k++) a[k] += c[k]; }
  if (a[0] == 0 || a[0] > 100000u) return;
  float n = (float)a[0];
  fprintf(f, "t=%d %s in %u frames, applied %u, dropped: few samples %u, high error %u, ambiguous %u, d 0/big %u; average d (%.1f, %.1f) px, average error %.3f\n",
          t, tf >= 1.5f ? "texto2: notice" : "world icons at 60: icon", a[0], a[1], a[2], a[3], a[4], a[5], (int32_t)a[6] / n, (int32_t)a[7] / n, a[8] / 1000.0f / n);
}
#define AVISO_FIRME_DEF 0.0f
/* (RC21f) EXT 15872 = 'ICF1' + 15879 = keys: cb_ic firme(): small world icons (tune icone_firme) and world prompts (tune aviso_firme)
 * measured on the game's HUD layer, whole and half way in the generated frame. Both 0 = RC21e. Counters 15874..15878 once a second. */
static void firme_tick(pid_t pid, FILE *f, int t) {
  static int pk = -1; int k = (tune_num("icone_firme", 1.0f) >= 0.5f ? 1 : 0) | (tune_num("aviso_firme", AVISO_FIRME_DEF) >= 0.5f ? 2 : 0); if (!g_lp) return;
  uint32_t mg = k ? 0x49434631u : 0u, kv = (uint32_t)k, a[4] = {0, 0, 0, 0}, mx = 0; static const uint32_t z[5] = {0};
  for (uint32_t i = 0; i < g_lp->nimages; i++) if (g_lp->images[i].w == 64 && g_lp->images[i].h == 1 && g_lp->images[i].fmt == 22) { uint64_t b = lp_img_addr((int)i);
    uint32_t c[5]; if (g_lp->images[i].size < 65536u) continue;
    kernel_proc_copyin(pid, &kv, b + 15879 * 4, 4); kernel_proc_copyin(pid, &mg, b + 15872 * 4, 4);
    if (!k || kernel_proc_copyout(pid, b + 15874 * 4, c, sizeof c) || c[0] > 100000u) continue;
    kernel_proc_copyin(pid, z, b + 15874 * 4, sizeof z); for (int j = 0; j < 4; j++) a[j] += c[j]; if (c[4] > mx) mx = c[4]; }
  if (k != pk) { pk = k; fprintf(f, "t=%d icone_firme=%d aviso_firme=%d\n", t, k & 1, k >> 1); }
  if (a[0] || a[2] || a[3]) fprintf(f, "t=%d steady icon/notice: moved in %u frames (%u groups), held by the last d %u, stopped %u, largest d %u px\n", t, a[0], a[1], a[2], a[3], mx); }
static void s2_write(pid_t pid, FILE *f, int t, int list) {
  static int prev = -1, prevw = -1; int ei = -1, e = g_cg_hold ? 0 : s2_eff(), w = (int)(tune_num("sombra2", 1.0f) + 0.5f);
  if (!g_lp) return;
  for (uint32_t i = 0; i < g_lp->nimages; i++) if (g_lp->images[i].w == 64 && g_lp->images[i].h == 1 && g_lp->images[i].fmt == 22) { ei = (int)i; break; }
  if (ei < 0) return;
  float v = (float)e; kernel_proc_copyin(pid, &v, lp_img_addr(ei) + 113 * 4, 4);
  { /* (sombra_fix) EXT 127 = temporal stability of sombra2 B (lwa2: previous caster kept while it explains, weight slews; cam2: one
     * failed camera frame fades instead of switching off). Live, default 1; 0 = the TEST90 image */
    static int sfp = -1; int sf = tune_num("sombra_fix", 1.0f) >= 0.5f; float fv = sf ? 1.0f : 0.0f; kernel_proc_copyin(pid, &fv, lp_img_addr(ei) + 127 * 4, 4);
    if (sf != sfp) { sfp = sf; fprintf(f, "t=%d sombra_fix=%d (stability of the NPC shadow in shadow2 B)\n", t, sf); } }
  { /* (RC18 lixo_marca) EXT 33: the game's -10000 "no vector" marker (cutscene bars) is no vector only in that pixel (gdec/gmont/gdec2),
     * the mid frame is not copied for it. Live, default 1; 0 = 0x4C5A3030 = the old rule (markers count as garbage). Every EXT of the pipe. */
    static int lmp = -1; int lm = tune_num("lixo_marca", 1.0f) >= 0.5f; uint32_t lv = lm ? 0u : 0x4C5A3030u;
    uint32_t cg[2] = {g_cg_t0, g_cg_dir};
    /* (RC20) EXT 39 = 'CGP1' while Adaptive load is paused (g_cg_hold): lap2/lwa2 (car-shadow light, static-light fix) and mbl2/mbl2r
     * (XRS Smoothing, Soft edges, screen-edge blur) leave at once = the pause really cuts GPU time. 0 otherwise (Adaptive off = as RC19). */
    uint32_t cp = g_cg_hold ? 0x43475031u : 0u;
    for (uint32_t i = 0; i < g_lp->nimages; i++) if (g_lp->images[i].w == 64 && g_lp->images[i].h == 1 && g_lp->images[i].fmt == 22) { kernel_proc_copyin(pid, &lv, lp_img_addr((int)i) + 33 * 4, 4); kernel_proc_copyin(pid, cg, lp_img_addr((int)i) + 34 * 4, 8); kernel_proc_copyin(pid, &cp, lp_img_addr((int)i) + 39 * 4, 4); }
    if (lm != lmp) { lmp = lm; fprintf(f, "t=%d lixo_marca=%d (%s)\n", t, lm, lm ? "marker -10000 = no vector for that pixel only, the middle does not become a copy because of it" : "old rule: the marker counts as garbage"); } }
  { /* (RC19 cnt_leve) EXT 36 = 'CNT1': with the counter/menu drawn, gmont's lean variant also runs in the 8x8 groups far from them
     * (vg_sync_gmont cnt_far; same image, proven on the bench). Live, default 1; 0 = RC18 (the full variant on the whole frame). */
    static int clp = -1; int cl = tune_num("cnt_leve", 1.0f) >= 0.5f; uint32_t cv = cl ? 0x434E5431u : 0u;
    for (uint32_t i = 0; i < g_lp->nimages; i++) if (g_lp->images[i].w == 64 && g_lp->images[i].h == 1 && g_lp->images[i].fmt == 22) kernel_proc_copyin(pid, &cv, lp_img_addr((int)i) + 36 * 4, 4);
    if (cl != clp) { clp = cl; fprintf(f, "t=%d cnt_leve=%d (%s)\n", t, cl, cl ? "counter/menu: complete only near them" : "counter/menu: complete over the whole frame"); } }
  { /* (RC19 atraso_fix) EXT 37 = 'ATR1': vg_sync_rsv (the fallback generated frame, written in the real list) is the real frame itself.
     * It is what the screen shows on a gate skip and what stays up while the game's next frame is late (the last queued flip is
     * that buffer): a pushed copy held 33-50 ms flickered (shadow, edges). With the gate open the mid list rewrites every pixel. */
    static int afp = -1; int af = tune_num("atraso_fix", 1.0f) >= 0.5f; uint32_t av = af ? 0x41545231u : 0u;
    for (uint32_t i = 0; i < g_lp->nimages; i++) if (g_lp->images[i].w == 64 && g_lp->images[i].h == 1 && g_lp->images[i].fmt == 22) kernel_proc_copyin(pid, &av, lp_img_addr((int)i) + 37 * 4, 4);
    if (af != afp) { afp = af; fprintf(f, "t=%d atraso_fix=%d (%s)\n", t, af, af ? "skip or late game: repeats the real frame" : "skip or late game: real frame pushed half a step (RC18)"); } }
  { /* (RC20 texto_fix) EXT 38 = 'TXF1': world-anchored HUD (prompt/text on a car or shop, hudm "moves with the world") comes whole
     * from N+1 in the generated frame (gmont), the samples that would bring a copy of it keep N+1, and cb_ic leaves those blocks.
     * Live, default 1; 0 = RC19 (that HUD interpolated with the vector behind it = letters of two positions); 2 = 'TXF2': also the
     * whole prompt moves half way with ONE offset (cb_ic texto2, 4K only), ambiguous = mode 1. */
    static int txp = -1; float tf = tune_num("texto_fix", 1.0f); int tx = tf >= 1.5f ? 2 : tf >= 0.5f; uint32_t xv = tx == 2 ? 0x54584632u : tx ? 0x54584631u : 0u;
    for (uint32_t i = 0; i < g_lp->nimages; i++) if (g_lp->images[i].w == 64 && g_lp->images[i].h == 1 && g_lp->images[i].fmt == 22) kernel_proc_copyin(pid, &xv, lp_img_addr((int)i) + 38 * 4, 4);
    if (tx != txp) { txp = tx; fprintf(f, "t=%d texto_fix=%d (%s)\n", t, tx, tx == 2 ? "notice/text tied to the world: whole, halfway with a single offset (60; only in 4K, ambiguous = mode 1)" : tx ? "notice/text tied to the world: whole from N+1; a small world icon moves as a whole (60)" : "notice/text tied to the world: interpolated (RC19)"); } }
  if (list) { static uint32_t z[64]; kernel_proc_copyin(pid, z, lp_img_addr(ei) + 122 * 4, 4); kernel_proc_copyin(pid, z, lp_img_addr(ei) + 125 * 4, 8);
    kernel_proc_copyin(pid, z, lp_img_addr(ei) + 128 * 4, sizeof z); }
  if (e != prev || w != prevw || list) { prev = e; prevw = w;
    fprintf(f, "t=%d sombra2=%d effective=%d (%s)%s\n", t, w, e, e == 1 ? "A bridge/own car + B light with what casts the shadow" : e == 2 ? "A only" : e == 3 ? "B only" : "off",
            e == w || w < 1 || w > 3 ? "" : !(g_leve2 & LV2_GDEC) && (w == 1 || w == 2) ? " - A needs gdec2 (leve2 bit 2)" : !(g_leve2 & LV2_LAP) ? " - B needs lap2 (leve2 bit 4)" : " - B needs cam2 (leve2 bit 16; without memvet/layer)"); }
  b2_write(pid, f, t, ei);   /* (TEST92-BLUR2) */
}
