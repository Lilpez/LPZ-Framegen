/* Copyright (C) 2026 LPZ — SPDX-License-Identifier: GPL-3.0-or-later */
/* Menoli mihawk - flip-hook routine injected into the game (position independent).
 * The injector builds everything (code, weights, descriptors, ready command lists) in the
 * memory this routine allocates. Mode 1 (snapshot) submits one list once; mode 2 (live) copies
 * the list for the current buffer into the game's DCB, flips the generated frame and then
 * calls the original flip. */
#include "state.h"
typedef int (*fn_alloc_t)(int64_t, int64_t, uint64_t, uint64_t, int, int64_t *);
typedef int (*fn_map_t)(void **, uint64_t, int, int, int64_t, uint64_t);
typedef uint64_t (*fn_dmsize_t)(void);
typedef int (*fn_munmap_t)(void *, uint64_t);
typedef int (*fn_release_t)(int64_t, uint64_t);
typedef void *(*fn_mmap_t)(void *, uint64_t, int, int, int, int64_t);
struct agc_submit { void *words; uint32_t word_count; uint8_t flag; uint8_t pad[3]; };
typedef int (*fn_submit_t)(struct agc_submit *);
typedef void *(*fn_setflip_t)(void *, int, int, unsigned, int64_t);
typedef uint32_t (*fn_wait_t)(uint32_t **, uint32_t, uint32_t, uint32_t, int);
typedef int (*fn_rate_t)(int, int);
typedef int (*fn_fstat_t)(int, uint64_t *);
typedef int (*fn_usleep_t)(unsigned);
typedef int (*fn_vblank_t)(int, uint64_t *);   /* sceVideoOutGetVblankStatus: [0] = vblank count */
typedef int (*fn_padread_t)(int, uint8_t *);
typedef int (*fn_grow_t)(void *, uint32_t, void *);   /* the game's own "list full" routine: (list, words, context) */
struct agc_cb { uint32_t *bottom, *top, *up, *down; };

static __attribute__((noinline)) void mh_setup(struct mh_state *s) {
  s->stage = 1;
  s->fmt = *(volatile uint8_t *)MH_FMT_ADDR;
  if (s->fmt != 28 && s->fmt != 24) { s->stage = -4; return; }   /* SDR (28) or HDR (24, 10-bit) */
  uint64_t pool = ((fn_dmsize_t)s->fn_dmsize)();
  int64_t phys = 0;
  s->rc_alloc = ((fn_alloc_t)s->fn_alloc)(0, (int64_t)pool, s->size, 0x200000, 12, &phys);
  s->phys = phys;
  if (s->rc_alloc < 0) { s->stage = -1; return; }
  void *va = 0;
  s->rc_map = ((fn_map_t)s->fn_map)(&va, s->size, 0x33, 0, phys, 0x200000);
  s->va = (uint64_t)va;
  if (s->rc_map < 0) { ((fn_release_t)s->fn_release)(phys, s->size); s->stage = -2; return; }
  void *stg = ((fn_mmap_t)s->fn_mmap)(0, MH_STG_SIZE, 3, 0x1002, -1, 0);   /* PROT_RW, MAP_ANON|MAP_PRIVATE */
  s->stg = (uint64_t)stg;
  if (!stg || (int64_t)s->stg == -1) { s->rc_stg = -1; s->stg = 0; }
  s->stage = 3;                 /* the injector fills the memory (through stg) and moves to stage 5 */
}
static __attribute__((noinline)) void mh_snapshot(struct mh_state *s, int idx) {
  uint32_t *w = (uint32_t *)(s->va + s->off_stream + 2 * MH_STREAM_SLOT);
  (void)idx;
  struct agc_submit d = { w, s->slot_words[2], 0, {0, 0, 0} };
  s->rc_submit = ((fn_submit_t)s->fn_submit)(&d);
  s->stage = s->rc_submit == 0 ? 6 : -3;
}
static __attribute__((noinline)) int mh_live(struct mh_state *s, struct agc_cb *cb, int idx, int handle, int solo, int dbl) {
#ifdef FOUR_BUF
  /* with the 4th buffer, dbl selects the mid-frame list (double area): no buffer wait, no history count */
#endif
  if (idx < 0 || idx > 1) { s->skip_idx++; return 0; }
  { const uint64_t *a = (const uint64_t *)s->ui; uint64_t *b = (uint64_t *)(s->va + s->off_ui);   /* menu text */
    for (uint32_t i = 0; i < (MH_UI_BYTES + 7) / 8; i++) b[i] = a[i];
#ifdef LPZ_LATENCY_TEST   /* warp / anti-lag only fit in latency-test builds */
    uint32_t *bw = (uint32_t *)b;   /* words 13..15: right stick now, previous, strength */
    bw[13] = s->stk[0][0] | ((uint32_t)s->stk[0][1] << 8) | ((uint32_t)s->stk[2][0] << 16) | ((uint32_t)s->stk[2][1] << 24); bw[14] = s->stk[1][0] | ((uint32_t)s->stk[1][1] << 8); bw[15] = s->warp_pct;   /* words 9..11 belong to the menu and are not written here */
    { const uint64_t *G = (const uint64_t *)GB_CAM_VA;   /* game camera (right, forward, up, position) for the GPU: words 256..271 */
#pragma clang loop unroll(disable)
      for (int i = 0; i < 8; i++) b[128 + i] = G[i]; }
#endif
  }
  uint32_t nv = s->nvar ? s->nvar : 1;
  uint32_t slot = solo ? s->solo0 + (uint32_t)idx : (uint32_t)idx * nv + s->hist % nv;
  if (slot >= 8) return 0;
  uint32_t *up = cb->up, n = dbl ? s->dbl_words[idx] : s->slot_words[slot];
  if (!n) return 0;
  if (!up || !cb->down || up < cb->bottom || up > cb->down) { s->skip_bad++; return 0; }
  if (!s->cb_dumped) { const uint64_t *c = (const uint64_t *)cb; for (int i = 0; i < 16; i++) s->cb_dump[i] = c[i]; s->cb_dumped = 1; }
  { uint64_t sp = (uint64_t)(cb->down - up); uint32_t b = (uint32_t)(sp >> 10); s->sp_hist[b > 15 ? 15 : b]++;
    if (!s->sp_min || sp < s->sp_min) s->sp_min = (uint32_t)sp; }
  uint32_t need = (s->use_ib ? 4u : n) + (dbl ? 64 : 32) + (s->margin ? s->margin : 512);
  if ((uint64_t)(cb->down - up) < need && s->use_grow) {             /* ask the game for a new block, as it does itself */
    uint64_t fn = ((uint64_t *)cb)[4], ctx = ((uint64_t *)cb)[5];
    if (fn >= 0x400000ULL && fn < 0x9400000ULL && ctx) {
      s->grow_calls++;
      ((fn_grow_t)fn)(cb, need, (void *)ctx);
      up = cb->up;
      if (up && cb->down && up >= cb->bottom && up <= cb->down && (uint64_t)(cb->down - up) >= need) s->grow_ok++;
    }
  }
  if (!up || !cb->down || up < cb->bottom || up > cb->down) { s->skip_bad++; return 0; }
  if ((uint64_t)(cb->down - up) < need) { s->skip_space++; return 0; }
  /* wait until the 3rd buffer has left the screen/queue before writing to it */
  uint32_t *w = up;
#ifdef LPZ_TS_PRE   /* GPU clock at the end of the game's frame, before our buffer wait */
  if (s->ts_pre && !solo && !dbl) { w[0] = 0xc0064900u; w[1] = (5u << 8) | 20u; w[2] = 0x60000000u; w[3] = (uint32_t)s->ts_pre; w[4] = (uint32_t)(s->ts_pre >> 32); w[5] = w[6] = w[7] = 0; w += 8; up = w; }
#endif
  if (s->fn_wait && !solo && !dbl) {
    int32_t tgt = s->gen_idx + (idx & (s->ex_order >> 1));   /* low latency: game buffer 1 -> predicted frame in the 4th buffer */
    uint32_t rc = ((fn_wait_t)s->fn_wait)(&w, 32, 0, (uint32_t)handle, tgt);
    s->wait_rc = (int32_t)rc;
    if (rc != 0 || w != up + 32) { s->skip_wait++; cb->up = up; return 0; }
    if (dbl) {                                     /* the 4th buffer must have left the screen/queue too */
      rc = ((fn_wait_t)s->fn_wait)(&w, 32, 0, (uint32_t)handle, s->gen_idx2);
      if (rc != 0 || w != up + 64) { s->skip_wait++; cb->up = up + 32; return 0; }   /* the first wait is already in the list; leaving it is harmless */
    }
  }
  uint64_t src_va = dbl ? s->va + s->off_dbl + (uint64_t)idx * MH_DBL_SLOT : s->va + s->off_stream + (uint64_t)slot * MH_STREAM_SLOT;
  uint32_t *src = (uint32_t *)src_va;
  /* indirect list (IB): per-frame values go straight into the list in GPU memory */
  uint32_t *dst = s->use_ib ? src : w;
  if (!s->use_ib) for (uint32_t i = 0; i < n; i++) w[i] = src[i];
  for (int j = 0; j < (dbl ? 4 : 3); j++) {        /* FPS counter: values of the previous second */
    uint32_t o = dbl ? s->dbl_ov[idx][j] : s->slot_ov[slot][j];
    if (o && o + 2 < n) { dst[o] = s->ov_real10; dst[o + 1] = s->ov_tela10; dst[o + 2] = s->ov_on; }
  }
  if (!dbl && s->slot_rc[slot] && s->slot_rc[slot] < n) dst[s->slot_rc[slot]] = s->rc_scale;
  if (!dbl) { uint32_t co = s->slot_cap[slot][0], cl = s->slot_cap[slot][1];      /* capture section runs only on the requested frame */
    if (co && cl >= 2 && co + cl <= n) {                               /* (2.x) also with lista_ib: before, the IB list ran the capture every frame */
      if (s->cap_req && !solo) { s->cap_req = 0; s->cap_done++; if (s->use_ib) dst[co] = 0xc0037600u; }   /* IB: the list is the stored one; put back its first word (SET_SH_REG of 3, checked by the injector) */
      else dst[co] = 0xc0001000u | ((cl - 2) << 16);                   /* NOP that skips the section */
    } }
  if (!solo && !dbl) s->hist++;
  if (s->use_ib) {                                 /* INDIRECT_BUFFER: 4 words in the game's list */
    __asm__ volatile("sfence" ::: "memory");
    w[0] = 0xc0023f00u; w[1] = (uint32_t)src_va; w[2] = (uint32_t)(src_va >> 32) & 0xffffu; w[3] = n | (1u << 23);
    cb->up = w + 4;
  } else cb->up = w + n;
  s->last_words = (uint32_t)(cb->up - up);
  return 1;
}
static __attribute__((noinline)) void mh_copy(struct mh_state *s) {
  if (s->stg && s->copy_len <= MH_STG_SIZE && s->copy_off + s->copy_len <= s->size) {
    const uint64_t *src = (const uint64_t *)s->stg; uint64_t *dst = (uint64_t *)(s->va + s->copy_off);
    for (uint64_t i = 0; i < s->copy_len / 8; i++) dst[i] = src[i];
  }
  s->copy_done = s->copy_seq;
}
/* (TEST93-TAA) lista de captura do upscaler do jogo (propria, 1 por quadro pedido pela rotina do apply): 4 palavras (IB) antes
 * das listas do XRS, so com folga de sobra na lista do jogo (nunca pede bloco novo). */
static __attribute__((noinline)) void mh_taa(struct mh_state *s, struct agc_cb *cb, int idx) {
  uint32_t a = s->taa_arm - 1, *up = cb->up; s->taa_arm = 0;
  if (a >= 16 || idx < 0 || idx > 1 || !s->taa_list || s->rest_hold || !up || !cb->down || up < cb->bottom || up > cb->down || (uint64_t)(cb->down - up) < 64) { s->taa_skip++; return; }
  uint64_t l = s->taa_list + (uint64_t)(a * 2 + (uint32_t)idx) * 0x400u;
  up[0] = 0xc0023f00u; up[1] = (uint32_t)l; up[2] = (uint32_t)(l >> 32) & 0xffffu; up[3] = s->taa_words | (1u << 23);
  cb->up = up + 4; s->taa_emit++;
}
static __attribute__((noinline)) void mh_teardown(struct mh_state *s) {
  s->stage = 8;   /* mh_pad stops writing to the memory before munmap */
  if (s->stg) { s->rc_stg_unmap = ((fn_munmap_t)s->fn_munmap)((void *)s->stg, MH_STG_SIZE); s->stg = 0; }
  if (s->va) { s->rc_munmap = ((fn_munmap_t)s->fn_munmap)((void *)s->va, s->size); s->va = 0; }   /* once only */
  if (s->phys) { s->rc_release = ((fn_release_t)s->fn_release)(s->phys, s->size); s->phys = 0; }
  s->stage = 9;
}

/* Hook on the game's scePadReadState: stores the buttons; while the menu is open the game sees an idle pad. */
__attribute__((section(".text.pad")))
int mh_pad(int handle, uint8_t *data) {
  struct mh_state *s = (struct mh_state *)MH_STATE_ADDR;
#ifdef LPZ_LATENCY_DIAG   /* anti-lag and pad diagnostics */
  uint64_t tid; __asm__ volatile("mov %%fs:0, %0" : "=r"(tid));   /* thread id from TLS */
  s->pad_tid = tid;
  if (s->pad_since == 0 && s->fn_rpad) ((void (*)(uint64_t))s->fn_rpad)(s->rpad_arg);   /* (RC24) anti-lag: the game reads the pad on its logic thread, not on the flip thread */
#endif
  int rc = ((fn_padread_t)s->fn_padread)(handle, data);
#ifdef LPZ_LATENCY_DIAG
  { uint32_t lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); s->pad_last_tsc = ((uint64_t)hi << 32) | lo; }
  s->pad_since++;
#endif
#ifndef LPZ_LATENCY_TEST   /* counters nobody reads in latency-test builds */
  s->pad_rc = (uint32_t)rc;
#endif
  /* The game may read more than one pad: keep the state of each and OR them together. */
  uint32_t hk = (uint32_t)handle + 1; int k = 0;   /* +1 so that 0 means a free slot */
  while (k < 4 && s->pad_h[k] != hk) k++;
  if (k == 4) { k = 0; while (k < 4 && s->pad_h[k]) k++; }
  if (k == 4) k = (int)(hk & 3);
  s->pad_h[k] = hk; s->pad_hb[k] = (rc == 0 && data) ? *(uint32_t *)data : 0;
  s->pad_buttons = s->pad_hb[0] | s->pad_hb[1] | s->pad_hb[2] | s->pad_hb[3];
  if (rc == 0 && data) {
    uint32_t b = *(uint32_t *)data;
    s->pad_or |= b; s->pad_seq++;
    for (int i = 0; i < 4; i++) s->pad_sticks[i] = data[4 + i];
#ifdef LPZ_LATENCY_TEST
#ifndef LPZ_NO_ROLLBACK_HOLD   /* stick hold on release (only used with warp) */
    { /* auto_rl[0][0] = last strong value (|x-128| > 50). On release with the camera ahead (thp != 0) the game
 * keeps receiving it while the camera asks (auto_k). auto_pad: 0 off-centre, 1 released, 2 holding. */
      const volatile uint32_t *cm = (const volatile uint32_t *)GB_CAMDIR_VA;
      unsigned real = data[6], d = real > 128 ? real - 128 : 128 - real;
      if (cm[0] & 0x40u) {
        if (d > 44) { if (s->auto_pad || d >= s->auto_rl[0][1]) { s->auto_rl[0][0] = (uint8_t)real; s->auto_rl[0][1] = (uint8_t)d; } s->auto_pad = 0; }   /* 44 = the game's dead zone; keep the peak of the push */
        else {
          if (!s->auto_pad) s->auto_pad = (cm[12] << 1) ? 2 : 1;   /* cm[12] = thp (float bits): camera is ahead */
          else if (!s->auto_k) s->auto_pad = 1;
          if (s->auto_pad == 2) data[6] = s->auto_rl[0][0];
        }
        /* Vertical hold: auto_rl[1][0] = held value, auto_rl[1][1] = state (0 off-centre, 1 released, 2 holding),
         * auto_rl[2][1] = camera request; cm[57] = thv */
        { unsigned ry = data[7], e = ry > 128 ? ry - 128 : 128 - ry; uint8_t *y = s->auto_rl[1];
          if (e > 44) { y[0] = (uint8_t)ry; y[1] = 0; }
          else { if (!y[1]) y[1] = (cm[57] << 1) ? 2 : 1; else if (!s->auto_rl[2][1]) y[1] = 1;
                 if (y[1] == 2) data[7] = y[0]; }
          /* diagnostic ring of reads: raw Y, Y state, thv != 0 */
          if (cm[27] != 1) { uint8_t i = (uint8_t)(16 + (s->auto_left++ & 15)); s->auto_rl[i][0] = (uint8_t)ry; s->auto_rl[i][1] = (uint8_t)(y[1] | ((cm[57] << 1) ? 4 : 0)); } }
      }
    }
#endif
    s->stk[2][0] = s->stk[1][0]; s->stk[2][1] = s->stk[1][1];   /* [2] = two reads back */
    s->stk[1][0] = s->stk[0][0]; s->stk[1][1] = s->stk[0][1];
    s->stk[0][0] = data[6]; s->stk[0][1] = data[7];   /* right-stick history */
    if (s->stage == 5 && !s->req_stop) { volatile uint32_t *g = (volatile uint32_t *)(s->va + s->off_ui);
      (void)g; ++s->pad_since;     /* written straight to GPU memory */
      uint32_t lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); uint32_t r = (s->ring_i - 1) & 31;   /* first read after the flip entry */
      if (!s->ring[r].pad_cnt++) s->ring[r].pad_age = (uint32_t)((((uint64_t)hi << 32) | lo) - s->ring[r].tsc); }
#endif
    if (s->menu_open || (s->mask_c1 && (b & s->mask_c1) == s->mask_c1) || (s->mask_c2 && (b & s->mask_c2) == s->mask_c2)) {
      *(uint32_t *)data = b & 0x80000000u;
      data[4] = data[5] = data[6] = data[7] = 0x80; data[8] = data[9] = 0;
#ifndef LPZ_LATENCY_TEST
      s->pad_masked++;
#endif
    }
    if (s->pause_inj) { *(uint32_t *)data |= 0x8u; s->pause_inj--; }   /* big menu: inject Options to pause/resume the game */
  }
  return rc;
}
/* Hook on the game's sceVideoOutSetFlipRate: menus and cutscenes ask for 30 Hz; while frame generation
 * runs the request is recorded and held so the output stays at 60 Hz. Otherwise it passes through. */
__attribute__((section(".text.rate")))
int mh_rate(int handle, int rate) {
  struct mh_state *s = (struct mh_state *)MH_STATE_ADDR;
  s->game_rate_calls++; s->game_rate_last = rate;
  if (s->magic == MH_MAGIC && s->stage == 5 && !s->req_stop && s->rate_mode == 1 && rate != 0) { s->game_rate_held++; return 0; }
  return ((fn_rate_t)s->fn_rate_game)(handle, rate);
}
__attribute__((section(".text.entry")))
void *mh_flip(void *dcb, int handle, int idx, unsigned mode, int64_t arg) {
  struct mh_state *s = (struct mh_state *)MH_STATE_ADDR;
  s->calls++;
  if (s->magic == MH_MAGIC) { s->game_flip_mode = mode; if (s->force_vsync && (mode == 2 || mode == 3 || mode == 6)) mode = 1; }   /* no tearing: flip on vsync only */
  if (s->magic == MH_MAGIC) {
    if (s->stage == 5 && !s->req_stop && s->disp_buf0 &&                 /* the game's display changed: stop for good */
        (*(volatile uint64_t *)(0x400000ULL + GB_DISP_BUF0) != s->disp_buf0 ||
         *(volatile uint64_t *)(0x400000ULL + GB_DISP_BUF0 + 32) != s->disp_buf1 ||
         *(volatile uint8_t *)(0x400000ULL + GB_DISP_RESET) != s->disp_reset ||   /* one byte; 0xE3BDD41/42 are other game flags */
         *(volatile uint8_t *)MH_FMT_ADDR != s->disp_fmt)) { s->disp_trip = 1; s->req_stop = 1; }
    if (s->stage == 0) mh_setup(s);
    else if (s->stage == 3 && s->copy_seq != s->copy_done) mh_copy(s);
    else if (s->stage == 5 && !s->req_stop) {
      if (s->copy_seq != s->copy_done) mh_copy(s);   /* copy requested while frame generation is on (tables rebuilt) */
      if (s->taa_arm) mh_taa(s, (struct agc_cb *)dcb, idx);   /* (TEST93-TAA) */
      if (s->mode == 1) mh_snapshot(s, idx);
      else {
        int late = 0;                               /* the game was late: two generated frames instead of one */
        uint32_t held = 0;                          /* how long the queue limiter held this frame */
        if (s->fn_flipstatus) {                     /* pacing diagnostics + queue limiter */
          uint64_t st[16]; for (int q = 0; q < 16; q++) st[q] = 0;
          uint32_t lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
          ((fn_fstat_t)s->fn_flipstatus)(handle, st);
          if (s->fn_vblank) { uint64_t vb[8]; for (int q = 0; q < 8; q++) vb[q] = 0; if (!((fn_vblank_t)s->fn_vblank)(handle, vb)) s->vbl_count = vb[0]; }
          uint32_t r = s->ring_i++ & 31;
          uint64_t now = ((uint64_t)hi << 32) | lo, before = s->ring[(r - 1) & 31].tsc;
          s->ring[r].tsc = now; s->ring[r].flips = st[0]; s->ring[r].last_flip_tsc = st[2];
          s->ring[r].pad_cnt = 0; s->ring[r].pad_age = 0;
          s->ring[r].gcq = (uint32_t)st[6]; s->ring[r].pending = (uint32_t)(st[6] >> 32); s->ring[r].curbuf = (uint32_t)st[7]; s->ring[r].idx = (uint32_t)idx;
#ifdef LPZ_LATENCY_DIAG
          { uint64_t tid; __asm__ volatile("mov %%fs:0, %0" : "=r"(tid)); s->ring[r].pad_thr = (uint16_t)(tid == s->pad_tid); s->flip_tid = tid; }
          s->ring[r].pad_age = s->pad_last_tsc && now > s->pad_last_tsc ? (uint32_t)(now - s->pad_last_tsc) : 0; s->ring[r].pad_cnt = (uint16_t)s->pad_since; s->pad_since = 0;
#endif
          uint32_t waited = 0, pend = (uint32_t)(st[6] >> 32);
          /* Display balance: each game frame brings 2 flips (2 refreshes). If the game took longer the balance
           * grows; past 3/4 of a refresh an extra frame goes in (3 flips) and one refresh is deducted. */
#ifndef FOUR_BUF   /* no extra frame with the 4th buffer */
          if (s->dbl_on && s->dbl_ticks && before && s->fg_on) {
            int64_t v = (int64_t)s->dbl_ticks, dt = (int64_t)(now - before);
            int64_t acc = dt > 6 * v ? 0 : s->dbl_acc + dt - 2 * v;          /* pause/loading: reset */
            if (acc > 2 * v) acc = 2 * v;
            if (acc < -2 * v) acc = -2 * v;
            if (acc > v * 3 / 4 && pend <= s->dbl_pend_max) late = 1;
            s->dbl_acc = acc;
          } else s->dbl_acc = 0;
#else
          (void)before; (void)late;
#endif
          int32_t lim = s->fila_max;   /* always 2 flips per game frame: generated + real, or the real one twice */
          if (lim > 0 && s->fn_usleep && s->rate_mode) {
            /* Floor: the game is not released before min_ticks after the previous release, so it never runs
             * at 60. The injector sets min_ticks only while frames are being generated. */
            /* Steadiness: with one extra flip queued and the next flip less than early_ticks away, release now. */
            while (((int32_t)pend > lim + (s->early_ticks && s->dbl_ticks && (int32_t)pend == lim + 1 && st[2] && now - st[2] + s->early_ticks >= s->dbl_ticks) || now - s->rel_tsc < s->min_ticks) && waited < 40000) {
              s->fast_n += (int32_t)pend <= lim;   /* half-ms steps held by the floor alone */
              ((fn_usleep_t)s->fn_usleep)(500); waited += 500;
              for (int q = 0; q < 16; q++) st[q] = 0;
              ((fn_fstat_t)s->fn_flipstatus)(handle, st); pend = (uint32_t)(st[6] >> 32);
              __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); now = ((uint64_t)hi << 32) | lo;
            }
            s->rel_tsc = now;
            if (waited) { s->lat_waits++; s->lat_wait_us += waited; if (waited >= 40000) s->lat_timeouts++; }
          }
          s->ring[r].wait_us = waited; s->ring[r].pend_after = pend;
          held = waited;
          if (s->fn_rflip) ((void (*)(struct mh_state *, uint32_t))s->fn_rflip)(s, r);   /* (RC24) */
        }
        int want = 1;   /* always 60 Hz while running (switching to 30 Hz would change the video mode) */
        /* The game may fall back to 30 Hz by itself (mission, menu, subtitles). With frame generation on, ask
         * for 60 Hz again when the limiter held 4 frames in a row for 8 ms or more, and every 300 frames
         * anyway (from PR #25). */
        s->held_run = held >= 8000 ? s->held_run + 1 : 0;
        if (s->fn_fliprate && (s->rate_mode != want || (want == 1 && !s->rate_hooked && (s->held_run >= 4 || ++s->rate_tick >= 300)))) {   /* with the rate hook the game cannot go back to 30 Hz */
          s->rc_rate = ((fn_rate_t)s->fn_fliprate)(handle, want == 1 ? 0 : 1);
          if (s->rate_mode == want && s->held_run >= 4) { s->rate_fix++; s->held_run = 0; }
          s->rate_mode = want; s->rate_set++; s->rate_tick = 0;
        }
        int dup = 1;
        if (s->fg_on && !s->rest_hold && (!s->veil || s->ex_order)) {   /* veil: only XRS keeps generating while hidden */
          if (0) {
#ifndef FOUR_BUF
          } else if (late && !s->ex_order && s->gen_idx2 >= 0 && idx >= 0 && idx <= 1 && s->dbl_words[idx] && mh_live(s, (struct agc_cb *)dcb, idx, handle, 0, 1)) {
            dup = 0;
            s->gen_frames += 2; s->dbl_frames++; s->dbl_acc -= (int64_t)s->dbl_ticks;
            ((fn_setflip_t)s->fn_setflip)(dcb, handle, s->gen_idx, mode, arg);    /* t = 1/3 in the 3rd buffer */
            ((fn_setflip_t)s->fn_setflip)(dcb, handle, s->gen_idx2, mode, arg);   /* t = 2/3 in the 4th buffer */
#endif
          } else if (s->ex_order && idx >= 0 && idx <= 1) {
            /* Extrapolation: the real frame's flip goes into the list before our part. Our list starts by waiting
             * for the 3rd buffer to leave the screen; with the real flip after that wait the GPU would wait on
             * itself. The game gets the return value of its own frame's flip. */
            mh_live(s, (struct agc_cb *)dcb, idx, handle, 1, 0);   /* counter/menu drawn on the real frame before its flip */
            void *rr = ((fn_setflip_t)s->fn_setflip)(dcb, handle, idx, mode, arg);
#ifdef FOUR_BUF
            if (s->dbl_words[idx]) mh_live(s, (struct agc_cb *)dcb, idx, handle, 0, 1);   /* XRS Sync: the mid list rewrites the generated frame of N when the gate allows */
#endif
            if (mh_live(s, (struct agc_cb *)dcb, idx, handle, 0, 0) && !s->veil) {
              s->gen_frames++; s->ex_frames++;
              ((fn_setflip_t)s->fn_setflip)(dcb, handle, s->gen_idx + (idx & (s->ex_order >> 1)), mode, arg);
            } else if (s->rate_mode == 1) {                   /* no predicted frame: show the real one twice (the game stays at 30) */
              struct agc_cb *cb = (struct agc_cb *)dcb;
              if (cb->up && cb->down && cb->up >= cb->bottom && cb->up <= cb->down && (uint64_t)(cb->down - cb->up) >= 96)
                ((fn_setflip_t)s->fn_setflip)(dcb, handle, idx, mode, arg);
            }
            return rr;
          } else if (mh_live(s, (struct agc_cb *)dcb, idx, handle, 0, 0)) {
            s->gen_frames++; dup = 0;
            ((fn_setflip_t)s->fn_setflip)(dcb, handle, s->gen_idx, mode, arg);   /* generated frame in the 3rd buffer */
          }
        } else if (!s->rest_hold && mh_live(s, (struct agc_cb *)dcb, idx, handle, 1, 0)) s->solo_frames++;
        /* Output stays at 60 Hz. With no generated frame (off, loading, paused) the real frame is shown twice. */
        if (dup && s->rate_mode == 1 && idx >= 0 && idx <= 1) {
          struct agc_cb *cb = (struct agc_cb *)dcb;
          if (cb->up && cb->down && cb->up >= cb->bottom && cb->up <= cb->down && (uint64_t)(cb->down - cb->up) >= 96)
            ((fn_setflip_t)s->fn_setflip)(dcb, handle, idx, mode, arg);
        }
      }
    } else if (s->req_stop && (s->stage == 3 || s->stage == 5 || s->stage == 6 || s->stage == -3)) {
      if (s->rate_mode == 1 && s->fn_fliprate) { s->rc_rate_back = ((fn_rate_t)s->fn_fliprate)(handle, 1); s->rate_mode = 2; }   /* back to 30 Hz */
      if (++s->after_stop >= 8) mh_teardown(s);
    }
  }
  return ((fn_setflip_t)s->fn_setflip)(dcb, handle, idx, mode, arg);
}
