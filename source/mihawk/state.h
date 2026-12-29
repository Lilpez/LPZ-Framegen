/* Copyright (C) 2026 LPZ — SPDX-License-Identifier: GPL-3.0-or-later */
/* Menoli mihawk - MihawkGen running inside the game. State shared between the blob and the injector. */
#pragma once
#include <stdint.h>
#include "../shared/game_build.h"
/* State area, free bss memory of the game: address per game version in shared/game_build.h (page choice for 01.002.001 by Kuri - LPZ;
 * blob/sub/sub0/taa carry it as a constant: tools/port_blobs.py). */
#if defined(LPZ_INJECTOR) && defined(GB_OWN_VA)
/* 01.003.001: normally the page that boot3's routine mapped into the game (GB_OWN_VA); the old place only when that page is missing */
static uint64_t g_state_va = GB_STATE_VA;
#define MH_STATE_ADDR g_state_va
#else
#define MH_STATE_ADDR GB_STATE_VA
#endif
/* the blob has no fixed address: it lives at the end of the game's .eh_frame (shared/ehcave.h); main.c defines MH_BLOB_ADDR */
#define MH_BLOB_MAX   0x1900ULL   /* = EH_BLOB_MAX */
#define MH_MAGIC      0x38304C4F4E454D4DULL /* "MMENOL08" */
#define MH_FMT_ADDR   (0x400000ULL + GB_DISP_FMT)
#define MH_OFF_STREAM 0x70000ULL            /* same as MP_OFF_STREAM in pipe.h */
#define MH_STREAM_SLOT 0x8000ULL            /* streams: k=0, k=1, snapshot */
#define MH_PAD_GOT    (0x400000ULL + GB_GOT_PAD)
#define MH_RATE_GOT   (0x400000ULL + GB_GOT_RATE)   /* sceVideoOutSetFlipRate in the game's GOT (NID CBiu4mCE1DA) */
#define MH_OFF_UI     0xC0000ULL            /* same as MP_OFF_UI */
#define MH_UI_ROWS 16
#define MH_UI_COLS 44
#define MH_UI_BYTES (64 + MH_UI_ROWS * MH_UI_COLS + MH_UI_ROWS)
#define MH_DONE_VALUE 0x600DF00Du
struct mh_state {
  uint64_t magic;
  uint64_t fn_dmsize, fn_alloc, fn_map, fn_munmap, fn_release, fn_setflip, fn_submit;
  uint64_t size;                         /* bytes to allocate */
  uint64_t calls, gen_frames, skip_space, skip_bad, skip_idx;
  int32_t stage, req_stop, mode, after_stop;
  int32_t rc_alloc, rc_map, rc_submit, rc_munmap, rc_release, fmt;
  int64_t phys; uint64_t va;
  uint32_t slot_words[8], last_words;    /* words of each list (slot) */
  uint32_t snap_idx, pad;
  uint64_t fn_mmap, stg;                 /* staging area (shared memory, 1 MiB) */
  int32_t rc_stg, rc_stg_unmap;
  uint64_t copy_off, copy_len;           /* request: copy stg[0..len) to va+off */
  uint32_t copy_seq, copy_done;
  int32_t gen_idx, wait_rc;              /* index of the 3rd display buffer */
  uint64_t fn_wait, skip_wait;           /* sceAgcDriverWaitUntilSafeForRendering */
  uint64_t fn_fliprate; int32_t rate_set, rc_rate, rc_rate_back, rate_tick;   /* sceVideoOutSetFlipRate; rate_set counts the calls */
  int32_t rate_fix, held_run;            /* ask for 60 Hz again after the game fell back to 30 Hz (from PR #25); frames held in a row */
  /* time floor per game frame (rdtsc; 0 = off) and how many frames came too early */
  uint64_t min_ticks, rel_tsc; uint32_t fast_n, rate_hooked;   /* rel_tsc: release time of the previous frame; fast_n: half-ms steps held by the floor alone; rate_hooked: rate hook active */
  /* on-screen FPS counter */
  uint32_t ov_on, ov_real10, ov_tela10, pad6;
  uint32_t slot_ov[8][3];                /* [slot][overlay j]: position (words) of the 3 parameters */
  /* pacing diagnostics: per flip call, rdtsc + sceVideoOutGetFlipStatus */
  uint64_t fn_flipstatus; uint32_t ring_i, pad7;
  /* queue limiter (latency): before the frame, wait until pending <= fila_max (0 = off) */
  uint64_t fn_usleep; int32_t fila_max, pad8; uint64_t lat_waits, lat_wait_us, lat_timeouts;
  struct { uint64_t tsc, flips, last_flip_tsc; uint32_t pending, curbuf, idx, gcq, wait_us, pend_after; uint32_t pad_age; uint16_t pad_cnt, pad_thr; } ring[32];   /* pad_age: rdtsc from the last pad read to this flip; pad_cnt: reads since the previous flip; pad_thr: 1 = same thread as the flip */
  /* pad: hook on the game's scePadReadState (GB_GOT_PAD) */
  uint64_t fn_padread; uint32_t pad_buttons, pad_seq, pad_or, menu_open, pad_masked, pad_rc;
  uint8_t pad_sticks[4];
  /* menu: frame generation on/off, button combos hidden from the game, sharpness, menu text */
  int32_t fg_on, rate_mode;              /* rate_mode: 0 = untouched, 1 = 60 Hz, 2 = 30 Hz */
  uint32_t mask_c1, mask_c2;             /* combos (3 buttons): with all pressed the game sees an idle pad */
  uint32_t slot_rc[8], rc_scale;         /* RCAS: position of the push constant in each slot, and its value (float) */
  /* lists: live = slot k * nvar + (hist % nvar); "game only" = solo0 + k; snapshot = slot 2 (MihawkGen) */
  uint64_t off_stream, off_ui;
  uint32_t nvar, hist, solo0, pipe_kind;  /* pipe_kind: 0 MihawkGen, 1..3 LSFG (flow 50/65/75%) */
  int32_t use_ib, ex_order;              /* use_ib 1: the list goes in through an INDIRECT_BUFFER (4 words); ex_order 1: extrapolation (the real frame is shown before the predicted one) */
  uint32_t solo_frames;
  /* free space in the game's list (words) per frame, and the list structure (to find the grow request) */
  uint32_t sp_hist[16], sp_min, margin;   /* sp_hist[i]: frames with space in [i*1024, (i+1)*1024) */
  uint64_t cb_dump[16]; uint32_t cb_dumped, use_grow;   /* use_grow: ask for more space through the game's own routine */
  uint32_t grow_calls, grow_ok;
  /* capture (diagnostic): list section that runs only when cap_req is set; otherwise a NOP */
  uint32_t slot_cap[8][2];                /* [slot]: position and size (words) of the section */
  uint32_t cap_req, cap_done;
  /* Extra frame: when the game is late, 2 generated frames (t = 1/3 in the 3rd buffer, 2/3 in the 4th)
   * instead of 1. Own lists at va + off_dbl + k * MH_DBL_SLOT. */
  uint64_t off_dbl, dbl_ticks;           /* dbl_ticks: one display refresh (16.67 ms) in rdtsc */
  int64_t dbl_acc;                       /* balance: game time - time covered by the flips sent (rdtsc) */
  uint32_t dbl_words[2], dbl_ov[2][4];
  int32_t gen_idx2, dbl_on;              /* gen_idx2: index of the 4th buffer (-1 = none) */
  uint32_t dbl_pend_max, dbl_frames;     /* only double while the queue has at most dbl_pend_max pending flips */
  uint32_t game_flip_mode, force_vsync;  /* flip mode the game asks for; force_vsync 1 = modes without vsync (2 hsync, 3/6 window) become vsync */
  uint64_t fn_vblank, vbl_count;         /* sceVideoOutGetVblankStatus: display vblanks (the injector measures the refresh rate) */
  uint64_t fn_rate_game;                 /* original sceVideoOutSetFlipRate (the game calls it through the blob) */
  uint32_t game_rate_calls, game_rate_held; int32_t game_rate_last, rate_pad0009;   /* game requests; requests held at 60 Hz; last value */
  /* The game's display when frame generation started (idea from gk-lpz-lsfg): if the game swaps display
   * buffers, format (HDR/SDR) or raises the reset flag, generation stops until the game is reopened. */
  uint64_t disp_buf0, disp_buf1;
  uint32_t disp_reset, disp_fmt, disp_trip, disp_pad;
  /* more than one pad read by the game: last state of each; pad_buttons = OR of all */
  uint32_t pad_h[4], pad_hb[4];
  /* Rest-mode pause: set by the injector on the console's first suspend notice, cleared on wake.
   * While set no list of ours reaches the GPU; the real frame is shown twice. */
  uint32_t rest_hold, rest_holds;
  uint32_t ex_frames, warp_pct;         /* extrapolation: frames with the real one before the predicted one; warp strength (0..150 %) */
  uint8_t stk[4][2];                     /* right stick (x, y) of the game's last 4 reads, [0] = newest */
  /* Scripted right stick X for automated tests: auto_rl[k] = {value 0..255, game reads}; auto_n = 0 disables. */
#ifdef LPZ_AUTO_TEST   /* test builds only (the state has to fit in 0xF00) */
  uint8_t auto_rl[32][2]; uint8_t auto_n, auto_k, auto_left, auto_pad;
#endif
  /* Anti-lag: the game waits its turn in the queue after building the frame (pad already read). Here the
   * wait moves to before the pad read: on the first read after each flip, sleep al_us. 0 = off. */
  uint64_t pad_last_tsc, pad_tid, flip_tid; uint32_t pad_since, al_us, al_slept, al_n;
  uint8_t ui[MH_UI_BYTES];               /* copied to va + MH_OFF_UI every frame */
  uint64_t ts_pre;                       /* address of the GPU clock written before our wait (0 = not written) */
  uint64_t early_ticks;                  /* release the game up to this long (rdtsc) before the next flip, with one extra flip queued (0 = off) */
  uint32_t pause_inj, veil;   /* pause_inj: pad reads that still receive Options (toggles the game's pause); veil: while loading, the generated frame is made but not shown */
  /* (TEST93-TAA) captura do upscaler do jogo (taa_hook.h): a rotina do apply (taa.c) pede a lista do quadro (taa_arm = k + 1) e o
   * flip a encaixa por INDIRECT_BUFFER antes de qualquer lista do XRS. Tudo 0 = nada acontece (chave taa_cap 0). */
  uint64_t taa_list; uint32_t taa_arm, taa_words, taa_emit, taa_skip;
  uint64_t fn_rpad, fn_rflip;   /* (RC24) rhythm routines in sub.c (anti-lag and its measurements): first pad read after a flip / after the queue limiter; 0 = none */
  uint64_t rpad_arg;   /* (RC25b) argument of fn_rpad: this struct for the routine; microseconds when the routine has no room and fn_rpad is the game's usleep (fixed anti-lag) */
};
#define MH_STG_SIZE 0x100000ULL   /* 1 MiB (the game refuses a larger mmap) */
#define MH_DBL_SLOT 0x10000ULL
#define MH_OFF_DBL 0x100000ULL           /* double lists (2 x 64 KiB) */
#define MH_OFF_DBL_TABLES 0x120000ULL    /* tables of the passes that write to the 4th buffer */
_Static_assert(sizeof(struct mh_state) <= 0xF00, "state too big");
