/* Copyright (C) 2026 LPZ — SPDX-License-Identifier: GPL-3.0-or-later */
/* (RC14) "MihawkGen" engine with "XRS Sync" on: the standalone "MihawkGen + Guard" chain, complete, in the XRS Sync mid
 * slot (interpolates N..N+1 right after N+1 arrives, no frame of extra delay). Built as EXL (g_cb_var 2, tune "fluxo 12").
 * The network is the GPL MihawkGen (github.com/mihawk-99/PS5_MihawkGen), the same MG pipe the standalone engine runs.
 *
 * Every one of the 69 standalone passes, 1:1 (sy_map / sy_why say where each went; the harness dumps and checks it):
 *  - 40 network passes (cap 2: down, pool, prep, conv, update, final_C, rcas) -> mid list, same kernels, bindings, fixed push
 *    constants and dispatch; the generated frame -3 becomes -4 (the G of the pair). final_C keeps its own 4K image and rcas.
 *  - 7 Guard passes (vg_clear, vg_ext, vg_maska/b/c, vg_guard, vg_blur) -> mid list after rcas, same bindings; the Guard kernel
 *    is the one the standalone uploads ("Guard: novo", guard_k.h, lsg_hud on in word 12). Previous depth = its OWN image 32,
 *    saved by vg_savedp at the end of the real list, as in the standalone (the mid list of N+1 runs before its real list, so
 *    at the next Guard it holds the depth of N, as at the standalone's next frame).
 *  - 6 captures (cap 1, armed only) -> real list, reading -4 (the frame the mid list just made).
 *  - vg_blur on the real frame and vg_savedp -> real list.
 *  - counter/menu: the standalone draws them on the real frame too (2 on -2, hoisted to the start of its list) and keeps the
 *    box static for the network with 2 saves (-2 -> images 1/2) + 2 restores (-> -1). XRS draws them on G only, so the
 *    network sees the real scene under the box and the counter/menu go on top of G (2 on -3 -> XRS's passes on G, same
 *    kernels): those 6 passes and images 1/2 have nothing to do here (harness: no counter/menu/copy writes -1/-2). The only
 *    visible difference: under the translucent menu panel the scene moves instead of being held. 2 on -1 are skipped by the
 *    standalone itself (lp_ov_skip). 4 FG-off passes (mode 4) -> the XRS FG-off list.
 * No XRS generation pass (rsv, flow, gdec, gmont, lens, shadows...): only the gate (timing counters) and XRS's counter/menu.
 * Memory: EX images not bound any more (XRS generation) are dead; the MG images go there, never on images 0-2, EXT (6), 7,
 * the game-vector copy (8-11) or the menu (74-78). Weights, image 32 and EXT 31 (mid -> real) are kept; the rest share by
 * lifetime (first fit). */
#pragma once
#define SY_NMG 69
#define SY_NMAX 256
#define SY_NSTUB 6     /* (RC25) kernels with the entry stub (256 bytes each) */
static int16_t g_sy_map[SY_NMAX];      /* source pass -> EXL pass, -1 = equivalent (g_sy_why) */
static const char *g_sy_why[SY_NMAX];
static int16_t g_sy_imap[SY_NMAX];     /* source image -> EXL image (-1 unused) */
static int g_sy_ncopy;                 /* (RC15) Lossless: history copies at the start of the mid list */
static const uint8_t *g_sy_hist;       /* (RC24b) lsfg_build.h (here too: the bench builds this file without it) */
static const uint8_t *g_sy_stk;        /* (RC25) same */
static uint8_t g_sy_stkv[SY_NMAX];
static int g_sy_fb = -1;                /* (RC24b) the pass that leaves the real frame in G (real list) */
static uint8_t g_sy_keep[SY_NMAX];     /* (RC24b) mid passes the next pair needs: they run on a gate skip too */
static int g_sy_guard0 = -1;           /* first Guard pass in EXL */
static int sy_writes(const struct lp_pass *p, int j) {   /* binding j of p is written (MG/EX conventions) */
  char t = p->type[j]; int ni = 0, li = -1; for (int q = 0; q < p->nbind; q++) if (p->type[q] == 'I') { ni++; li = q; }
  if (t == 'I') return ni == 1 || j == li || (p->nbind == 6 && j == 4) || (p->nbind == 5 && !memcmp(p->type, "ISSII", 5) && j >= 3) || (p->nbind == 3 && !memcmp(p->type, "IBB", 3) && j == 0);
  return 0;
}
/* (RC24b) the same for both engines, boxcopy and the Guard's buffers included (vg_clear BBB; vg_ext, vg_maska: the last one; vg_maskb/c: B) */
static int sy_wr(const struct lp_pass *p, int j, int lsl) {
  char t = p->type[j]; if (t == 'B') { for (int q = 0; q < p->nbind; q++) if (p->type[q] == 'I') return 0; return p->ref[j] != -11 && (!memcmp(p->type, "BBB", 3) || j == p->nbind - 1); }
  if (t != 'I') return 0;
  if (p->nbind == 2 && p->type[0] == 'I') return j == 1;
  return lsl ? 1 : sy_writes(p, j);
}
/* (RC25) lsl_portao 1: entry stub of a kernel that writes the frame. Reads UI word 408 (a scalar load; the list start invalidated the
 * scalar cache and only the gate ran since) and ends the wave when it is 0, else jumps to the kernel. Nothing but s100..s105 and
 * SCC changes: no kernel expects a value in them at the start (user SGPRs, ids and VGPRs untouched). Plain documented RDNA2 code, all
 * addresses relative to the program counter. at = where it goes, ui/code = targets (all relative to the allocation). */

static void sy_stub(uint32_t *w, uint64_t at, uint64_t ui, uint64_t code) {
  uint64_t pc = at + 4; int64_t du = (int64_t)(ui - pc), dc = (int64_t)(code - pc);
  w[0] = 0xbee41f00u;                                                        /* s_getpc_b64 s[100:101] (= the next instruction) */
  w[1] = 0x8066ff64u; w[2] = (uint32_t)du;                                   /* s_add_u32 s102, s100, lo(du) */
  w[3] = 0x82670065u | (du < 0 ? 0xc100u : 0x8000u);                         /* s_addc_u32 s103, s101, -1 or 0 */
  w[4] = 0xf4001a33u; w[5] = 0xfa000000u;                                    /* s_load_dword s104, s[102:103], 0 */
  w[6] = 0xbf8cc07fu;                                                        /* s_waitcnt lgkmcnt(0) */
  w[7] = 0xbf068068u;                                                        /* s_cmp_eq_u32 s104, 0 */
  w[8] = 0xbf850004u;                                                        /* s_cbranch_scc1 -> s_endpgm */
  w[9] = 0x8064ff64u; w[10] = (uint32_t)dc;                                  /* s_add_u32 s100, s100, lo(dc) */
  w[11] = 0x82650065u | (dc < 0 ? 0xc100u : 0x8000u);                        /* s_addc_u32 s101, s101, -1 or 0 */
  w[12] = 0xbe802064u;                                                       /* s_setpc_b64 s[100:101] */
  w[13] = 0xbf810000u;                                                       /* s_endpgm */
}
/* (RC15) lsl = 1: the same for "Lossless + Guard" (LG50, the player's pack). Its history is the 3-slot rotation of the alpha
 * outputs (list variants m5/m6/m7 = frame % 3: the newest goes into slot h, the readers take slots h-1/h-2). Here the variant
 * is always m5 (h = 0) and two copies per alpha output at the start of the mid list give every read slot the content it has in the
 * rotation: oldest (slot 1) <- previous (slot 2), then previous (slot 2) <- newest (slot 0); the m5 alpha then writes slot 0. A
 * slot no kept pass reads gets no copy. m6/m7 passes are the same passes with the slots rotated: replaced by the copies. */
static int sy_build2(const struct lp_pipe *L, int lsl) {
  const struct lp_pipe *X = &EXI;
  g_sy_hist = 0; g_sy_stk = 0; memset(g_sy_stkv, 0, sizeof g_sy_stkv); g_sy_fb = -1; memset(g_sy_keep, 0, sizeof g_sy_keep);
  g_cb_var = lsl ? 3 : 2; g_sy_ncopy = 0; g_cb_guard = 0; g_cb_gp0 = -1; g_cb_hold = -1; g_cb_lb0 = g_cb_lb1 = 0; g_sy_guard0 = -1;
  for (int i = 0; i < SY_NMAX; i++) { g_sy_map[i] = -1; g_sy_why[i] = "?"; g_sy_imap[i] = -1; }
  const int NP = (int)L->npasses;
  if (g_ex_src != &EX) return cb_fail(lsl ? "Lossless sync only at 4K output" : "MihawkGen sync only at 4K output");
  if (!lsl && (L->npasses != SY_NMG || L->nimages != 42 || !L->xpush || !L->init || L->images[30].w != 3840 || L->images[30].h != 2160)) return cb_fail("MihawkGen pipe changed (sync)");
  if (lsl && (!L->npasses || L->npasses > SY_NMAX || L->nimages > SY_NMAX - 79 || L->nkernels > 200 || L->scr_wave || L->xpush)) return cb_fail(!L->npasses ? "no lossless.pack" : "Lossless pack layout not supported (sync)");
  if (X->nimages != 79 || X->off_images != 0x200000 || X->total != 0x5e00000 || X->table_sz != 768 || L->table_sz != 768) return cb_fail("XRS pipe changed: sync layout not valid");
  /* ---- classify the 69 MG passes */
  static int cls[SY_NMAX]; int nnet = 0, nprep = 0, ncap = 0, nmen = 0, fc = -1, rc = -1, gq = -1, nvar = 0, ngen = 0;
  enum { C_NET, C_RESTORE, C_GUARD, C_GBLUR, C_CAP, C_OVG, C_OVPREV, C_RBLUR, C_SAVE, C_OVCUR, C_MENU, C_SAVEDP, C_VAR, C_MENUX };
  for (int i = 0; i < NP; i++) { const struct lp_pass *p = &L->passes[i];
    if (p->nbind == 11 && p->type[9] == 'I' && p->ref[9] == -3 && p->ref[10] == -11 && p->ref[6] == -22 && gq < 0) gq = i;
    if (!lsl && p->cap == 2 && p->nbind == 6 && !memcmp(p->type, "SSSSIS", 6) && p->ref[0] == -1 && p->ref[1] == -2) fc = i; }
  if (gq < 5 || (!lsl && fc < 0)) return cb_fail(lsl ? "Lossless pack: Guard pass not found" : "MihawkGen pipe: final or Guard pass not found");
  for (int i = 0; i < NP; i++) { const struct lp_pass *p = &L->passes[i]; int np = (int)L->kernels[p->k].npush, c = -1;
    if (p->mode == 4) { c = C_MENU; nmen++; }
    else if (lsl && (p->mode == 6 || p->mode == 7)) { c = C_VAR; nvar++; }
    else if (p->mode != 2 && !(lsl && p->mode == 5)) return cb_fail(lsl ? "Lossless pack: unexpected mode" : "MihawkGen pipe: unexpected mode");
    else if (p->cap == 2) { c = C_NET; nnet++; if (p->nbind == 2 && !memcmp(p->type, "II", 2) && p->ref[1] == -3) rc = i; }
    else if (p->cap == 1) { c = C_CAP; ncap++; }
    else { nprep++;
      if (i >= gq - 5 && i <= gq) c = C_GUARD;
      else if (i == gq + 1 && p->nbind == 6 && !memcmp(p->type, "TTBBIT", 6) && p->ref[4] == -3) c = C_GBLUR;
      else if (p->nbind == 6 && !memcmp(p->type, "TTBBIT", 6) && p->ref[4] == -2) c = C_RBLUR;
      else if (np == 6 && p->nbind == 2 && p->ref[1] == -1) c = C_RESTORE;
      else if (np == 6 && p->nbind == 2 && p->ref[0] == -2 && p->ref[1] >= 0) c = C_SAVE;
      else if (p->nbind == 2 && !memcmp(p->type, "TI", 2) && p->ref[0] == -21 && p->ref[1] >= 0) c = C_SAVEDP;
      else if ((np == 3 && p->nbind == 1) || (p->nbind >= 2 && p->type[0] == 'I' && p->type[1] == 'B' && p->ref[1] == -11))
        c = p->ref[0] == -3 ? C_OVG : p->ref[0] == -1 ? C_OVPREV : p->ref[0] == -2 ? C_OVCUR : -1;
      else if (lsl && i < gq - 5) { c = C_NET; nnet++; nprep--; for (int j = 0; j < p->nbind; j++) if (p->ref[j] == -3 && p->type[j] == 'I') ngen++; }   /* the Lossless core (mipmaps .. generate) */
      else if (lsl) { for (int j = 0; j < p->nbind; j++) if (p->ref[j] == -11) c = C_MENUX; } }   /* the big menu's own passes (lgmenu.h) */
    if (c < 0) { static char m[64]; snprintf(m, sizeof m, "%s: pass %d not understood", lsl ? "Lossless pack" : "MihawkGen pipe", i); return cb_fail(m); }
    cls[i] = c; }
  if (lsl) { int last = -1; for (int i = 0; i < NP; i++) if (cls[i] == C_NET) last = i;
    if (ngen != 1 || nvar < 2 || last < 0 || !(L->passes[last].nbind && L->passes[last].ref[L->passes[last].nbind - 1] == -3)) return cb_fail("Lossless pack: generate pass not found (sync)");
    for (int i = 0; i < NP; i++) if (cls[i] == C_VAR && !(i >= 2 && L->passes[i - (L->passes[i].mode - 5)].mode == 5 && L->passes[i - (L->passes[i].mode - 5)].k == L->passes[i].k)) return cb_fail("Lossless pack: history variants out of order"); }
  else if (nnet != 40 || nprep != 19 || ncap != 6 || nmen != 4 || rc != fc + 1) { static char m[96]; snprintf(m, sizeof m, "MihawkGen pipe: %d net %d prep %d capture %d menu, expected 40/19/6/4", nnet, nprep, ncap, nmen); return cb_fail(m); }
  /* ---- the XRS side: the gate (first mid pass) and the counter/menu tail (the passes after the last XRS generation pass) */
  int i0 = -1, it = -1;
  for (uint32_t i = 0; i < X->npasses; i++) if (X->passes[i].mode == 10) { i0 = (int)i; break; }
  if (i0 < 0 || X->passes[i0].nbind != 1 || X->passes[i0].type[0] != 'B' || X->passes[i0].ref[0] != -11) return cb_fail("XRS pipe changed: gate not found");
  for (uint32_t i = (uint32_t)i0 + 1; i < X->npasses; i++) if (X->passes[i].mode != 10) { it = (int)i; break; }
  if (it < 0) return cb_fail("XRS pipe changed: counter passes not found");
  for (uint32_t i = (uint32_t)it; i < X->npasses; i++) { const struct lp_pass *p = &X->passes[i];
    for (int j = 0; j < p->nbind; j++) { int m = p->ref[j]; char t = p->type[j];
      if (t == 'P' || t == 'U' || m == -2 || m == -3 || m == -4 || m == -11 || m == 6 || (m >= 74 && m <= 78)) continue;
      return cb_fail("XRS pipe changed: counter/menu pass binds something else"); } }
  /* ---- kernels: EX's (indices kept), then the MG ones used; vg_guard = the standalone's uploaded Guard (guard_k.h) */
  static int16_t kmap[256]; uint32_t nlk = 0;
  for (int k = 0; k < 256; k++) kmap[k] = -1;
  if (X->nkernels + L->nkernels + 1 > 255) return cb_fail("too many kernels (sync)");
  int kbox = -1; for (uint32_t i = 0; i < X->npasses && kbox < 0; i++) { const struct lp_pass *p = &X->passes[i]; if (X->kernels[p->k].npush == 6 && p->nbind == 2 && p->type[0] == 'I' && p->type[1] == 'I') kbox = p->k; }
  if (kbox < 0) return cb_fail("XRS pipe changed: boxcopy not found");
  const int kg = L->passes[gq].k;
  if (((L->kernels[kg].rsrc2 >> 1) & 31) != ((GDK_R2 >> 1) & 31) || L->kernels[kg].npush != 2) return cb_fail("Guard kernel layout changed");
  /* ---- passes */
  free(g_cb_xp); free(g_cb_xpo); g_cb_xp = 0; g_cb_xpo = 0;
  free(g_xk); free(g_xi); free(g_xp); free(g_xcon); free(g_xcode); free(g_xhi); g_xk = 0; g_xi = 0; g_xp = 0; g_xcon = 0; g_xcode = 0; g_xhi = 0;
  const uint32_t NPMAX = SY_NMAX, ni = X->nimages + L->nimages;
  g_xk = calloc(X->nkernels + L->nkernels + 1 + SY_NSTUB, sizeof *g_xk); g_xi = calloc(ni, sizeof *g_xi); g_xp = calloc(NPMAX, sizeof *g_xp);
  g_xcon = malloc(X->consts_len); g_cb_xp = calloc((size_t)NPMAX * 8, 4); g_cb_xpo = calloc(NPMAX, 1);
  if (!g_xk || !g_xi || !g_xp || !g_xcon || !g_cb_xp || !g_cb_xpo) return cb_fail("out of memory");
  if (L->consts_len > 0x800 || X->consts_len < 0x800) return cb_fail("pack constants do not fit");
  memcpy(g_xcon, X->consts, X->consts_len); memcpy(g_xcon, L->consts, L->consts_len);   /* as the combo: MG constants in the first 0x800 bytes (unused by XRS) */
  memcpy(g_xk, X->kernels, X->nkernels * sizeof *g_xk);
  memcpy(g_xi, X->images, X->nimages * sizeof *g_xi);
  const uint32_t kgd = X->nkernels + L->nkernels;   /* the Guard kernel slot (after every possible MG one) */
  uint32_t n = 0;
  #define SADD(q_, src_) do { if (n >= NPMAX) return cb_fail("internal: too many passes"); g_xp[n] = (q_); { int s_ = (src_); if (s_ >= 0 && s_ < SY_NMAX) g_sy_map[s_] = (int16_t)n; } n++; } while (0)
  /* remap an MG pass into EXL: kernel, images (MG image m -> X->nimages + m), -3 -> -4 */
  #define SMAP(q_, i_, mode_) do { q_ = L->passes[(i_)]; int kk_ = q_.k; \
      if ((i_) == gq) q_.k = (uint8_t)kgd; else { if (kmap[kk_] < 0) kmap[kk_] = (int16_t)(X->nkernels + nlk++); q_.k = (uint8_t)kmap[kk_]; } \
      q_.mode = (mode_); \
      for (int b_ = 0; b_ < q_.nbind; b_++) { char t_ = q_.type[b_]; int m_ = q_.ref[b_]; if (t_ == 'U' || t_ == 'P') continue; \
        if (m_ == -3) q_.ref[b_] = -4; else if (m_ >= 0) { if (m_ == L->null_img) q_.ref[b_] = 0; else { q_.ref[b_] = (int16_t)(X->nimages + m_); g_sy_imap[m_] = q_.ref[b_]; } } } } while (0)
  struct lp_pass q;
  SADD(X->passes[i0], -1);                                                           /* the gate: XRS Sync timing counters only */
  if (lsl) for (int ph = 0; ph < 2; ph++) for (int i = 0; i + 2 < NP; i++) {         /* (RC15) history copies: oldest <- previous, then previous <- newest */
    const struct lp_pass *a = &L->passes[i], *b = &L->passes[i + 1], *c = &L->passes[i + 2];
    if (a->mode != 5 || b->mode != 6 || c->mode != 7 || a->k != b->k || a->k != c->k || a->nbind != b->nbind || a->nbind != c->nbind) continue;
    int wr = 0; for (int j = 0; j < a->nbind; j++) if (a->type[j] == 'I' && (a->ref[j] != b->ref[j] || a->ref[j] != c->ref[j])) wr = 1;
    if (!wr) continue;   /* a reader run (the slots rotate in its inputs) */
    for (int j = 0; j < a->nbind; j++) { if (a->type[j] != 'I') continue;
      int s0 = a->ref[j], s1 = b->ref[j], s2 = c->ref[j], src = ph ? s0 : s2, dst = ph ? s2 : s1, rd = 0;
      if (s0 < 0 || s1 < 0 || s2 < 0 || s0 == s1 || s1 == s2 || s0 == s2) return cb_fail("Lossless pack: history slots not understood");
      for (int t = 0; t < NP && !rd; t++) if (cls[t] == C_NET) { const struct lp_pass *r = &L->passes[t]; for (int z = 0; z < r->nbind; z++) if (r->ref[z] == dst && r->type[z] != 'I') rd = 1; }
      if (!rd) continue;   /* nobody reads that slot (e.g. the oldest of most levels) */
      struct lp_pass cq; memset(&cq, 0, sizeof cq); cq.k = (uint8_t)kbox; cq.mode = 10; cq.nbind = 2; cq.type[0] = 'I'; cq.type[1] = 'I';
      cq.ref[0] = (int16_t)(X->nimages + src); cq.ref[1] = (int16_t)(X->nimages + dst); g_sy_imap[src] = cq.ref[0]; g_sy_imap[dst] = cq.ref[1];
      cq.push[4] = L->images[src].w; cq.push[5] = L->images[src].h; cq.gx = (uint16_t)((L->images[src].w + 7) / 8); cq.gy = (uint16_t)((L->images[src].h + 7) / 8);
      if (L->images[src].w != L->images[dst].w || L->images[src].h != L->images[dst].h || L->images[src].fmt != L->images[dst].fmt) return cb_fail("Lossless pack: history slots differ");
      SADD(cq, -1); g_sy_ncopy++; } }
  for (int i = 0; i < NP; i++) if (cls[i] == C_NET) {                                /* the network / Lossless core -> -4 */
    SMAP(q, i, 10); q.cap = 0; if (L->kernels[L->passes[i].k].npush < 6) q.push[5] = CB_LBAR;   /* light barrier between them, as in the approved combo */
    if (!lsl) { memcpy(g_cb_xp + 8 * n, L->xpush + 8 * i, 32); g_cb_xpo[n] = 1; }
    g_sy_why[i] = lsl ? (L->passes[i].mode == 5 ? "core (middle list, variant m5)" : "core (middle list)") : "network (middle list)"; SADD(q, i); }
  g_sy_guard0 = (int)n; g_cb_gp0 = (int)n;
  for (int i = 0; i < NP; i++) if (cls[i] == C_GUARD || cls[i] == C_GBLUR) { SMAP(q, i, 10); q.cap = 0; g_sy_why[i] = "Guard (middle list)"; SADD(q, i); }
  for (int i = 0; i < NP; i++) if (cls[i] == C_CAP) { SMAP(q, i, 2); g_sy_why[i] = "capture (real list, armed)"; SADD(q, i); }
  for (int i = 0; i < NP; i++) if (cls[i] == C_RBLUR) { SMAP(q, i, 2); g_sy_why[i] = "blur of the real frame (real list)"; SADD(q, i); }
  { struct lp_pass cq; memset(&cq, 0, sizeof cq); cq.k = (uint8_t)kbox; cq.mode = 2; cq.nbind = 2; cq.type[0] = 'I'; cq.type[1] = 'I';   /* (RC24b) the real frame, as shown, goes into its G before the */
    cq.ref[0] = -2; cq.ref[1] = -3; cq.push[4] = 3840; cq.push[5] = 2160; cq.gx = 480; cq.gy = 270;   /* counter/menu passes (XRS: vg_sync_rsv): what a gate skip leaves on screen. Before, nothing wrote G: it kept a frame from 2 pairs ago */
    g_sy_fb = (int)n; SADD(cq, -1); }
  for (uint32_t i = (uint32_t)it; i < X->npasses; i++) SADD(X->passes[i], -1);      /* XRS counter/menu on G, FG-off list */
  for (int i = 0; i < NP; i++) if (cls[i] == C_SAVEDP) { SMAP(q, i, 2); g_sy_why[i] = "previous depth (end of the real list)"; SADD(q, i); }
  for (int i = 0; i < NP; i++) switch (cls[i]) {
    case C_VAR: g_sy_why[i] = "m6/m7 rotation variant: replaced by the copies (always m5)"; break;
    case C_MENUX: g_sy_why[i] = "big menu: the one of XRS in G"; break;
    case C_RESTORE: g_sy_why[i] = "no function: the counter never goes to -1/-2 (only in G)"; break;
    case C_SAVE: g_sy_why[i] = "no function: only feeds the restoration"; break;
    case C_OVG: g_sy_why[i] = "XRS counter/menu in G (same kernel)"; break;
    case C_OVPREV: g_sy_why[i] = "also skipped when alone (lp_ov_skip)"; break;
    case C_OVCUR: g_sy_why[i] = "not drawn in the real frame: XRS shows it in G"; break;
    case C_MENU: g_sy_why[i] = "FG-off list of XRS"; break; }
  #undef SMAP
  #undef SADD
  for (uint32_t k = 0; k < L->nkernels; k++) if (kmap[k] >= 0) g_xk[kmap[k]] = L->kernels[k];
  g_xk[kgd] = L->kernels[kg];
  /* ---- images: MG ones copied; EX ones bound by nothing here are dead (size 0) except the reserved */
  static uint8_t used[512]; memset(used, 0, sizeof used);
  for (uint32_t i = 0; i < n; i++) for (int j = 0; j < g_xp[i].nbind; j++) { int m = g_xp[i].ref[j]; char t = g_xp[i].type[j]; if (t != 'U' && t != 'P' && m >= 0 && (uint32_t)m < ni) used[m] = 1; }
  for (uint32_t i = 0; i < X->nimages; i++) { int rsv = i <= 2 || i == 6 || i == 7 || (i >= 8 && i <= 11) || (i >= 74 && i <= 78); if (!rsv && !used[i]) g_xi[i].size = 0; }
  for (uint32_t m = 0; m < L->nimages; m++) { g_xi[X->nimages + m] = L->images[m]; g_xi[X->nimages + m].off = 0xffffffffu; if (!used[X->nimages + m] || (int)m == L->null_img) g_xi[X->nimages + m].size = 0; }
  /* ---- lifetimes in execution order: mid list (mode 10, array order), then the real list (mode 2) */
  static int pos[SY_NMAX], fu[512], lu[512];
  { int e = 0; for (uint32_t i = 0; i < n; i++) if (g_xp[i].mode == 10) pos[i] = e++; for (uint32_t i = 0; i < n; i++) if (g_xp[i].mode == 2) pos[i] = e++; for (uint32_t i = 0; i < n; i++) if (g_xp[i].mode != 2 && g_xp[i].mode != 10) pos[i] = e++; }
  for (uint32_t m = 0; m < ni; m++) { fu[m] = 1 << 30; lu[m] = -1; }
  static uint8_t pers[SY_NMAX]; memset(pers, 0, sizeof pers);
  for (uint32_t i = 0; i < n; i++) for (int j = 0; j < g_xp[i].nbind; j++) { int m = g_xp[i].ref[j]; char t = g_xp[i].type[j];
    if (t == 'U' || t == 'P' || m < (int)X->nimages || (uint32_t)m >= ni) continue;
    if (pos[i] < fu[m]) { fu[m] = pos[i]; pers[m - X->nimages] = !(sy_writes(&g_xp[i], j) || (t == 'B' && g_xp[i].nbind == 3 && !memcmp(g_xp[i].type, "BBB", 3))); }   /* first use a read: kept between frames */
    else if (pos[i] == fu[m] && sy_writes(&g_xp[i], j)) pers[m - X->nimages] = 0;
    if (pos[i] > lu[m]) lu[m] = pos[i]; }
  /* (RC24b) the mid passes that must run even on a gate skip. Start: images of the mid list read before this list writes them (they come
   * from the last pair: Lossless' alpha history) and those the real list reads (EXT -> blur of the real frame). Then backwards: the
   * passes that write them and what those read. None of them may write the frame. MihawkGen's network has no history. */
  { static uint8_t need[512], wm[512], wn[512]; memset(need, 0, sizeof need); memset(wm, 0, sizeof wm); memset(wn, 0, sizeof wn);
    for (uint32_t i = 1; i < n; i++) if (g_xp[i].mode == 10) for (int j = 0; j < g_xp[i].nbind; j++) if (sy_wr(&g_xp[i], j, lsl) && g_xp[i].ref[j] >= 0) wm[g_xp[i].ref[j]] = 1;
    for (int ls = 0; ls < 2; ls++) for (uint32_t i = 1; i < n; i++) { const struct lp_pass *p = &g_xp[i]; if (p->mode != (ls ? 2 : 10) || p->cap == 1) continue;
      for (int j = 0; j < p->nbind; j++) { int m = p->ref[j]; if (p->type[j] != 'U' && p->type[j] != 'P' && m >= (int)X->nimages && !sy_wr(p, j, lsl) && wm[m] && (ls || !wn[m])) need[m] = 1; }
      if (!ls) for (int j = 0; j < p->nbind; j++) if (sy_wr(p, j, lsl) && p->ref[j] >= 0) wn[p->ref[j]] = 1; }
    for (int i = (int)n - 1; i > 0; i--) { const struct lp_pass *p = &g_xp[i]; if (p->mode != 10) continue; int w = 0, g4 = 0;
      for (int j = 0; j < p->nbind; j++) if (sy_wr(p, j, lsl)) { int m = p->ref[j]; if (m < 0) g4 = 1; else if (need[m]) w = 1; }
      if (!w) continue;
      if (g4) return cb_fail("sync: a history pass writes the frame");
      g_sy_keep[i] = 1; for (int j = 0; j < p->nbind; j++) { int m = p->ref[j]; if (p->type[j] != 'U' && p->type[j] != 'P' && m >= (int)X->nimages) need[m] = 1; } } }
  if (L->init && L->init_img >= 0) pers[L->init_img] = 1;   /* the network weights: uploaded once */
  /* ---- memory: tables + code first, then kept images, then the others by lifetime */
  const struct cb_rg HP[3] = {{0x7c0000, 0x3370000}, {0x4290000, 0x5440000}, {0x5b10000, 0x5c00000}};   /* KEY/IDXA/IDXB/14/DA/DB/... dead; the vector copy (8-11) and the menu (74-78) kept */
  uint64_t tb = 2ULL * LP_NVAR * n * X->table_sz; tb = (tb + 0xffff) & ~0xffffULL;
  const uint32_t gdo = (L->code_len + 255) & ~255u;
  const uint32_t sto = (gdo + (uint32_t)sizeof GDK_CODE + 255) & ~255u;   /* (RC25) the stubs go after the Guard */
  g_xcode_len = sto + SY_NSTUB * 256;
  uint32_t heap0 = HP[0].a + (uint32_t)tb, xoff = heap0; heap0 += (g_xcode_len + 0xffff) & ~0xffffu;
  g_xcode_off = (uint32_t)X->off_images + xoff;
  static uint32_t ord[SY_NMAX]; uint32_t nplace = 0, npers = 0;
  uint32_t ha[3] = {heap0, HP[1].a, HP[2].a};   /* bump pointers for the kept images */
  for (uint32_t m = 0; m < L->nimages; m++) { uint32_t x = X->nimages + m; if (!g_xi[x].size) { g_xi[x].off = 0; continue; }
    if (!pers[m]) { ord[nplace++] = x; continue; }
    uint32_t sz = (g_xi[x].size + 0xffff) & ~0xffffu; int h = 2; while (h >= 0 && ha[h] + sz > HP[h].b) h--;   /* small first in the tail */
    if (h < 0) { h = 0; while (h < 3 && ha[h] + sz > HP[h].b) h++; }
    if (h >= 3) return cb_fail("no room for the MihawkGen kept images");
    g_xi[x].off = ha[h]; ha[h] += sz; npers++; }
  for (uint32_t a = 0; a < nplace; a++) for (uint32_t b = a + 1; b < nplace; b++) {
    uint32_t sa = g_xi[ord[a]].size, sb = g_xi[ord[b]].size; if (sb > sa || (sb == sa && fu[ord[b]] < fu[ord[a]])) { uint32_t t = ord[a]; ord[a] = ord[b]; ord[b] = t; } }   /* big first */
  uint32_t peak[3] = {ha[0], ha[1], ha[2]};
  for (uint32_t a = 0; a < nplace; a++) { uint32_t m = ord[a], sz = (g_xi[m].size + 0xffff) & ~0xffffu, at = 0; int hp;
    for (hp = 0; hp < 3; hp++) { at = ha[hp];
      for (int moved = 1; moved;) { moved = 0;
        for (uint32_t b = 0; b < a; b++) { uint32_t o = ord[b], osz = (g_xi[o].size + 0xffff) & ~0xffffu;
          if (fu[o] <= lu[m] && fu[m] <= lu[o] && cb_ov(at, at + sz, g_xi[o].off, g_xi[o].off + osz)) { at = g_xi[o].off + osz; moved = 1; } } }
      if (at + sz <= HP[hp].b) break; }
    if (hp == 3) { snprintf(g_combo_why, sizeof g_combo_why, "no room for the MihawkGen images (%u KiB)", sz >> 10); g_combo_ok = 0; return 0; }
    g_xi[m].off = at; if (at + sz > peak[hp]) peak[hp] = at + sz; }
  /* ---- code: the MG code, then the Guard of guard_k.h */
  g_xcode = calloc(1, g_xcode_len); g_xhi = malloc((L->nhipatch + sizeof GDK_HI / 2 + 1) * 4);
  if (!g_xcode || !g_xhi) return cb_fail("out of memory");
  memcpy(g_xcode, L->code, L->code_len); memcpy(g_xcode + gdo, GDK_CODE, sizeof GDK_CODE);
  g_xnhi = 0; for (uint32_t j = 0; j < L->nhipatch; j++) { if (L->hipatch[j] >= L->code_len / 4) return cb_fail("MihawkGen pipe: bad hipatch"); g_xhi[g_xnhi++] = L->hipatch[j]; }
  for (unsigned j = 0; j < sizeof GDK_HI / 2; j++) g_xhi[g_xnhi++] = gdo / 4 + GDK_HI[j];
  for (uint32_t k = 0; k < L->nkernels; k++) if (kmap[k] >= 0) { if (L->kernels[k].off >= L->code_len) return cb_fail("MihawkGen pipe: bad kernel offset"); g_xk[kmap[k]].off = L->kernels[k].off + g_xcode_off; }
  g_xk[kgd].off = g_xcode_off + gdo; g_xk[kgd].rsrc1 = GDK_R1; g_xk[kgd].rsrc2 = GDK_R2;
  uint32_t nst = 0;   /* (RC25) one stub per mid pass of the engine that writes the frame */
  for (uint32_t i = 1; i < n; i++) { const struct lp_pass *p = &g_xp[i]; if (p->mode != 10 || p->k < X->nkernels) continue;
    int wr = 0; for (int j = 0; j < p->nbind; j++) if (p->type[j] == 'I' && p->ref[j] == -4) wr = 1;
    if (!wr) continue;
    if (nst >= SY_NSTUB || kgd + 1 + nst > 255 || g_xk[p->k].scratch) return cb_fail("sync: too many passes write the frame");
    struct lp_kernel *s = &g_xk[kgd + 1 + nst]; *s = g_xk[p->k]; s->off = g_xcode_off + sto + nst * 256;
    sy_stub((uint32_t *)(g_xcode + sto + nst * 256), s->off, (uint64_t)X->off_ui + 408 * 4, g_xk[p->k].off); g_sy_stkv[i] = (uint8_t)(kgd + 1 + nst); nst++; }
  if (!nst) return cb_fail("sync: no pass writes the frame");
  { uint32_t nr = 0, nm = 0; for (uint32_t i = 0; i < n; i++) { if (g_xp[i].mode == 10) nm++; else if (g_xp[i].mode != 4) nr++; }
    if (nr * 60 + 400 > 0x8000 / 4 || nm * 60 + 400 > 0x10000 / 4) return cb_fail("lists too long"); }
  /* ---- the pipe */
  EXL = *X;
  EXL.kernels = g_xk; EXL.images = g_xi; EXL.passes = g_xp; EXL.consts = g_xcon;
  EXL.nkernels = kgd + 1 + nst; EXL.nimages = ni; EXL.npasses = n;
  EXL.off_tables = X->off_images + HP[0].a;
  if (L->init) { EXL.init = L->init; EXL.init_len = L->init_len; EXL.init_img = X->nimages + L->init_img; } else { EXL.init = 0; EXL.init_len = 0; }
  for (int c = 0; c < 8; c++) EXL.cap_img[c] = L->cap_img[c] ? (int)(X->nimages + L->cap_img[c]) : 0;
  EXL.cap_w = L->cap_w; EXL.cap_h = L->cap_h; EXL.cap_x = L->cap_x; EXL.cap_y = L->cap_y;
  g_cb_zb = (uint32_t)g_xp[g_sy_guard0].ref[0];   /* cb_upload_code zeroes 64 KiB there: the Guard row buffer (vg_clear rewrites it every frame; MG image 33) */
  if ((int)g_cb_zb < (int)X->nimages || g_xi[g_cb_zb].size < 0x10000) return cb_fail("internal: Guard row buffer");
  g_cb_npl = (uint32_t)nnet; g_cb_nmid = 0; for (uint32_t i = 0; i < n; i++) if (g_xp[i].mode == 10) g_cb_nmid++; g_cb_nimg = L->nimages;
  snprintf(g_combo_map, sizeof g_combo_map, "sync %s: tables %#lx (%lu KiB), extra code %#x (%u bytes), %u images kept, %u by lifetime, peak %#x/%#x/%#x", lsl ? "Lossless" : "MihawkGen",
           (unsigned long)EXL.off_tables, (unsigned long)(tb >> 10), g_xcode_off, g_xcode_len, npers, nplace, peak[0], peak[1], peak[2]);
  if (lsl) snprintf(g_combo_why, sizeof g_combo_why, "ok: Lossless sync: %d core + %d history copies + 7 Guard in the middle, %u passes (%u in the middle), 0 XRS generation passes", nnet, g_sy_ncopy, n, g_cb_nmid);
  else snprintf(g_combo_why, sizeof g_combo_why, "ok: MihawkGen sync: 40 network + 7 Guard in the middle, %u passes (%u in the middle), 0 XRS generation passes", n, g_cb_nmid);
  g_combo_ok = 1; g_sy_hist = g_sy_keep; g_sy_stk = g_sy_stkv;
  return 1;
}
static int sy_build(void) { return sy_build2(&MG, 0); }
static int sy_build_lsl(void) { return sy_build2(&LG50, 1); }
