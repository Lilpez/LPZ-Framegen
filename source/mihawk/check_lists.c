/* LPZ list checker (PC, no PS5 needed): runs the real list builder (lsfg_build.h) on the MihawkGen+Guard pipe and checks the
 * PM4 it emits: packet structure, skippable sections on packet boundaries, no pass running while one it depends on is in
 * flight, and (multi-frame simulation of the blob logic) that the reused pyramid never feeds the network stale data.
 * Build and run from the repo root (Linux/WSL gcc):
 *   gcc -O1 -DNEW -I source/mihawk source/mihawk/check_lists.c -o check_lists && ./check_lists 1 1
 * Arguments: sync_rapido cache_piramide. Exit code 0 = all checks passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <sys/types.h>
#include "state.h"
#define FONT_LEN 4096
#define OVK_R1 0x602c0003
#define OVK_R2 0x98c
#define GDK_R1 0x602c0007
#define GDK_R2 0x988
static int g_hdr;
static uint64_t g_va = 0x100000000ULL, g_game[2] = {0xA00000000ULL, 0xB00000000ULL}, g_gen = 0xC00000000ULL;
static uint32_t g_disp_fmt = 56;
static void tdesc(uint32_t *d, uint64_t addr, uint32_t w, uint32_t h, uint32_t layers, uint32_t fmt, uint32_t sw) {
  d[0] = (uint32_t)(addr >> 8);
  d[1] = ((uint32_t)(addr >> 40) & 0xff) | (fmt << 20) | (((w - 1) & 3u) << 30);
  d[2] = ((w - 1) >> 2) | ((h - 1) << 14) | 0x80000000u;
  d[3] = 0xfacu | (sw << 20) | ((layers > 1 ? 13u : 9u) << 28);
  d[4] = layers > 1 ? layers - 1 : 0; d[5] = 0x00400000u; d[6] = 0; d[7] = 0;
}
static uint32_t *sh(uint32_t *at, uint32_t reg, int n, const uint32_t *v) {
  at[0] = 0xc0007600u | ((uint32_t)n << 16); at[1] = (reg - 0xb000u) / 4u;
  for (int i = 0; i < n; i++) at[2 + i] = v[i];
  return at + 2 + n;
}
static uint32_t *barrier(uint32_t *at, uint64_t mk, uint32_t val) {
  at[0] = 0xc0000000u | (6u << 16) | (0x49u << 8); at[1] = (0x30cu << 12) | (5u << 8) | 20u;
  at[2] = 0x20000000u; at[3] = (uint32_t)mk; at[4] = (uint32_t)(mk >> 32); at[5] = val; at[6] = 0; at[7] = 0; at += 8;
  at[0] = 0xc0053c00u; at[1] = 3u | (1u << 4); at[2] = (uint32_t)mk; at[3] = (uint32_t)(mk >> 32); at[4] = val; at[5] = 0xffffffffu; at[6] = 4;
  return at + 7;
}
static uint32_t *g_push_at;
static int g_vg_stage = 2;
#ifdef NEW
static int g_sync_fast = 1, g_pyr_cache = 1;
#endif
#define NO_LSFG
#include "lsfg_build.h"
static int upload(pid_t pid, uint64_t va, const void *src, uint64_t len, FILE *f, const char *what) { (void)pid; (void)va; (void)src; (void)len; (void)f; (void)what; return 0; }

/* ------------------------------------------------------------------ checks */
static int errors;
#define FAIL(...) do { printf("FAIL: " __VA_ARGS__); printf("\n"); errors++; } while (0)
#ifndef NEW
static int lp_phys(int ref, int k) { (void)k; return ref; }
#endif
/* physical resource range of a binding (independent of lsfg_build.h's ls_range) */
static void res(const struct lp_pass *p, int j, int k, uint64_t *lo, uint64_t *hi, int *w) {
  int r = p->ref[j]; char t = p->type[j];
  *w = t == 'I' || t == 'B';
  if (r >= 0) { int q = lp_phys(r, k); *lo = g_lp->images[q].off; *hi = *lo + g_lp->images[q].size; }
  else if (t == 'B') { *lo = 1ULL << 50; *hi = *lo + 1; }
  else { *lo = 1ULL << 52; *hi = *lo + 1; }
}
struct disp { int pass; };
/* walks a list: packet structure, dispatches (pass recovered from the descriptor-table address), syncs.
 * skip_pyr / skip_cap: execute the sections as NOPs (what the blob does). Returns #dispatches. */
static int walk(const uint32_t *w, uint32_t n, int k, int h, uint32_t pyr0, uint32_t pyrn, uint32_t cap0, uint32_t capn,
                int skip_pyr, int skip_cap, int *order, int *nsync_light, int *nsync_full, int verbose) {
  uint32_t i = 0; int nd = 0, cur_table_pass = -1;
  int inflight[256], ninf = 0; *nsync_light = *nsync_full = 0;
  int pend_cspf = 0;
  int boundary_ok_p0 = !pyrn, boundary_ok_p1 = !pyrn, boundary_ok_c0 = !capn, boundary_ok_c1 = !capn;
  while (i < n) {
    if (i == pyr0) boundary_ok_p0 = 1;
    if (i == pyr0 + pyrn) boundary_ok_p1 = 1;
    if (i == cap0) boundary_ok_c0 = 1;
    if (i == cap0 + capn) boundary_ok_c1 = 1;
    if (pyrn && skip_pyr && i == pyr0) { i += pyrn; continue; }
    if (capn && skip_cap && i == cap0) { i += capn; continue; }
    uint32_t hd = w[i];
    if ((hd >> 30) != 3) { FAIL("k%d h%d: not a type-3 header at %u: %#x", k, h, i, hd); return -1; }
    uint32_t cnt = (hd >> 16) & 0x3fff, op = (hd >> 8) & 0xff, len = cnt + 2;
    if (i + len > n) { FAIL("k%d h%d: packet at %u runs past the end", k, h, i); return -1; }
    if (op == 0x76 && w[i + 1] == (0xb900u - 0xb000u) / 4u) {             /* user data: table address in v[2] */
      uint64_t tb = (uint64_t)w[i + 4] | (g_va & 0xffffffff00000000ULL);
      uint64_t base = g_va + g_lp->off_tables; uint64_t idx = (tb - base) / g_lp->table_sz;
      cur_table_pass = (int)(idx % g_lp->npasses);
      if ((int)(idx / g_lp->npasses) != k * LP_NVAR + h) FAIL("k%d h%d: table of another k/h", k, h);
    }
    if (op == 0x15) {                                                       /* DISPATCH_DIRECT */
      const struct lp_pass *p = &g_lp->passes[cur_table_pass];
      /* hazard check against everything in flight */
      for (int a = 0; a < ninf; a++) { const struct lp_pass *q = &g_lp->passes[inflight[a]];
        for (int x = 0; x < p->nbind; x++) { if (p->type[x] == 'P' || p->type[x] == 'U') continue;
          for (int y = 0; y < q->nbind; y++) { if (q->type[y] == 'P' || q->type[y] == 'U') continue;
            uint64_t l1, h1, l2, h2; int w1, w2; res(p, x, k, &l1, &h1, &w1); res(q, y, k, &l2, &h2, &w2);
            if (l1 < h2 && l2 < h1 && (w1 || w2)) { FAIL("k%d h%d skip_pyr%d: pass %d runs with pass %d in flight (binding %d/%d)", k, h, skip_pyr, cur_table_pass, inflight[a], x, y); goto next; } } } }
      next:
      inflight[ninf++] = cur_table_pass; order[nd++] = cur_table_pass;
      if (verbose) printf("  dispatch pass %d\n", cur_table_pass);
    }
    if (op == 0x46 && w[i + 1] == 0x407u) pend_cspf = 1;                   /* CS_PARTIAL_FLUSH */
    if (op == 0x58) {                                                       /* ACQUIRE_MEM */
      uint32_t g = w[i + 7];
      if (pend_cspf && (g & 0x380u) == 0x380u) { ninf = 0; (*nsync_light)++; }
      pend_cspf = 0;
    }
    if (op == 0x3c) { if (pend_cspf) { ninf = 0; (*nsync_full)++; } pend_cspf = 0; }   /* WAIT_REG_MEM after RELEASE_MEM */
    i += len;
  }
  if (i != n) FAIL("k%d h%d: walk ended at %u, list has %u", k, h, i, n);
  if (!boundary_ok_p0 || !boundary_ok_p1) FAIL("k%d h%d: pyramid section [%u,+%u) not on packet boundaries", k, h, pyr0, pyrn);
  if (!boundary_ok_c0 || !boundary_ok_c1) FAIL("k%d h%d: capture section [%u,+%u) not on packet boundaries", k, h, cap0, capn);
  if (ninf) FAIL("k%d h%d: %d dispatches still in flight at the end of the list", k, h, ninf);
  return nd;
}

int main(int argc, char **argv) {
  int verbose = argc > 1 && !strcmp(argv[1], "-v");
#ifdef NEW
  if (argc > 2) { g_sync_fast = atoi(argv[1]); g_pyr_cache = atoi(argv[2]); verbose = argc > 3; }
  printf("tree: NEW  sync_rapido=%d cache_piramide=%d\n", g_sync_fast, g_pyr_cache);
#else
  printf("tree: ORIGINAL\n");
#endif
  g_lp = &MG;
  static uint32_t streams[8][0x8000 / 4]; uint32_t words[8], cap[8][2], pyr[8][2], ovs[8][3], ovn;
  memset(pyr, 0, sizeof pyr);
  for (int k = 0; k < 2; k++) {
    for (int h = 0; h < LP_NVAR; h++) { int slot = k * LP_NVAR + h;
      words[slot] = lp_build_stream(streams[slot], k, h, 0, ovs[slot], &ovn, cap[slot]);
#ifdef NEW
      pyr[slot][0] = g_pyr_sec[0]; pyr[slot][1] = g_pyr_sec[1];
#endif
    }
    words[6 + k] = lp_build_stream(streams[6 + k], k, 0, 1, ovs[6 + k], &ovn, cap[6 + k]);
  }
  for (int s = 0; s < 8; s++) if (words[s] * 4 > 0x8000) FAIL("slot %d: %u words do not fit the slot", s, words[s]);
  /* structure + hazards, with the sections both skipped and executed */
  int order_full[512], nd_full = 0;
  for (int s = 0; s < 8; s++) {
    int k = s < 6 ? s / LP_NVAR : s - 6, h = s < 6 ? s % LP_NVAR : 0, order[512], nl, nf;
    for (int sp = 0; sp < 2; sp++) for (int sc = 0; sc < 2; sc++) {
      int nd = walk(streams[s], words[s], k, h, pyr[s][0], pyr[s][1], cap[s][0], cap[s][1], sp, sc, order, &nl, &nf, verbose && s == 0 && !sp && sc);
      if (s == 0 && !sp && sc) { memcpy(order_full, order, sizeof order); nd_full = nd;
        printf("slot0 (k0,h0), sections run except capture: %u words, %d dispatches, %d light syncs, %d full syncs\n", words[s], nd, nl, nf); }
      if (s == 0 && sp && sc) printf("slot0 with the pyramid section skipped: %d dispatches, %d light syncs, %d full syncs\n", nd, nl, nf);
    }
    if (s == 6) { int nd = walk(streams[s], words[s], k, h, 0, 0, cap[s][0], cap[s][1], 0, 1, order, &nl, &nf, 0);
      printf("slot6 (FG off): %u words, %d dispatches, %d light, %d full syncs\n", words[s], nd, nl, nf); }
  }
  printf("pyramid section per slot:"); for (int s = 0; s < 6; s++) printf(" [%u,+%u]", pyr[s][0], pyr[s][1]); printf("\n");
  printf("capture section per slot:"); for (int s = 0; s < 8; s++) printf(" [%u,+%u]", cap[s][0], cap[s][1]); printf("\n");
  /* order: every pass emitted, each once, dependency order kept (a pass reading X comes after the last earlier writer of X) */
  printf("dispatch order slot0:"); for (int d = 0; d < nd_full; d++) printf(" %d", order_full[d]); printf("\n");
  /* ---- multi-frame data-flow simulation of the pyramid cache (blob logic mirrored from blob.c) ---- */
  {
    int side[256]; memset(side, 0, sizeof side);          /* logical side of our images: 1 = from PREV, 2 = from CUR */
    for (uint32_t i = 0; i < g_lp->npasses; i++) { const struct lp_pass *p = &g_lp->passes[i];
      if (p->cap != 2 || p->nbind != 2 || p->type[0] != 'S' || p->type[1] != 'I') continue;
      int r = p->ref[0], sd = r == -1 ? 1 : r == -2 ? 2 : r >= 0 ? side[r] : 0;
      if (sd && p->ref[1] >= 0) side[p->ref[1]] = sd; }
    long tag_buf[256], tag_ver[256];                     /* PHYSICAL image -> (game buffer, version) it was made from */
    for (int i = 0; i < 256; i++) tag_buf[i] = tag_ver[i] = -1;
    long ver[2] = {0, 0}; uint32_t pyr_ok[2] = {0, 0}, hist = 0; long skips = 0, lists = 0, bad = 0;
    srand(1234);
    int idx = 0;
    for (int fr = 0; fr < 200000; fr++) {
      int r = rand() % 1000;
      idx = r < 15 ? idx : idx ^ 1;                       /* 1.5%: the game shows the same buffer index again */
      ver[idx]++;                                         /* the game drew a new frame into buffer idx */
      int gap = rand() % 1000 < 5, copy = rand() % 1000 < 3, solo = rand() % 1000 < 20, fail = rand() % 1000 < 10;
      /* blob, mh_flip stage 5 */
      if (gap) pyr_ok[0] = pyr_ok[1] = 0;
#ifndef MUT
      pyr_ok[idx] = 0;
#endif
      if (copy) pyr_ok[0] = pyr_ok[1] = 0;
      if (solo || fail) continue;                         /* no live list this frame */
      int slot = idx * LP_NVAR + (int)(hist % LP_NVAR), k = idx;
      int skip = pyr[slot][1] && pyr_ok[idx ^ 1];
      skips += skip; lists++;
      int order[512], nl, nf;
      int nd = walk(streams[slot], words[slot], k, (int)(hist % LP_NVAR), pyr[slot][0], pyr[slot][1], cap[slot][0], cap[slot][1], skip, 1, order, &nl, &nf, 0);
      for (int d = 0; d < nd; d++) { const struct lp_pass *p = &g_lp->passes[order[d]];
        /* reads of pyramid images must come from the right buffer and version */
        for (int j = 0; j < p->nbind; j++) { int lr = p->ref[j]; if (lr < 0 || lr >= 256 || !side[lr] || p->type[j] == 'I') continue;
          int ph = lp_phys(lr, k), want_b = side[lr] == 1 ? 1 - k : k;
          if (tag_buf[ph] != want_b || tag_ver[ph] != ver[want_b]) { if (bad++ < 5) FAIL("frame %d pass %d reads image %d (phys %d) made from buf %ld v%ld, wants buf %d v%ld (skip=%d)", fr, order[d], lr, ph, tag_buf[ph], tag_ver[ph], want_b, ver[want_b], skip); } }
        /* pyramid writes: tag = source */
        if (p->cap == 2 && p->nbind == 2 && p->type[1] == 'I' && p->ref[1] >= 0 && side[p->ref[1]]) {
          int src = p->ref[0], ph = lp_phys(p->ref[1], k);
          if (src == -1) { tag_buf[ph] = 1 - k; tag_ver[ph] = ver[1 - k]; }
          else if (src == -2) { tag_buf[ph] = k; tag_ver[ph] = ver[k]; }
          else { int ps = lp_phys(src, k); tag_buf[ph] = tag_buf[ps]; tag_ver[ph] = tag_ver[ps]; } }
      }
      hist++; pyr_ok[idx] = 1;                            /* mh_live success (not solo) */
    }
    printf("simulation: %ld live lists, pyramid of the previous frame reused in %ld (%.1f%%), stale reads: %ld\n", lists, skips, 100.0 * skips / (lists ? lists : 1), bad);
  }
  printf("errors: %d\n", errors);
  return errors != 0;
}
