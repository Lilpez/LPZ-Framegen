/* Copyright (C) 2026 LPZ - SPDX-License-Identifier: GPL-3.0-or-later */
/* (RC25d) live tune "passo_jogo": 0 = the game's own time step (default), 1 = measured.
 * Credit: ps5-mvfg (GPL-3.0, native/m3b3/loop_label_inline.inc, live_step) showed that this one value can be changed with the game running;
 * the code here is ours. What the value does, read in the game's timer (eboot 0x153ef6d..0x153f54e): every frame it measures the time since
 * the previous one and uses clamp(measured, MINIMUM, 1/15 s). This is that minimum. As shipped it is 1/30 s: a 36 ms frame already counts as
 * 36 ms, but the shorter frame that catches up after it counts as 33.3 ms, so the world runs a little ahead. With 1/3000 s
 * every frame counts its real time. The 1/15 s maximum (after a pause or a load) is the game's own and is the same in both. Nothing that
 * paces the frames reads the value: only that timer does, and the game writes it at start and when its graphics settings are applied. */
#pragma once
#define PASSO_AT    (0x400000ULL + GB_PASSO)   /* data segment, 4 bytes, aligned */
#define PASSO_STOCK 0x3d088889u   /* 1/30 s */
#define PASSO_MED   0x39aec33eu   /* 1/3000 s */
#define PASSO_OURS  "/data/lpz/passo_nosso"   /* pid of the game where the measured value is ours (if LPZ is restarted with the game open) */
static int g_passo_ours = -1;   /* -1 = not looked yet, 1 = the measured value there is ours */
static const char *passo_name(uint32_t v) { return v == PASSO_STOCK ? "original 1/30" : v == PASSO_MED ? "measured" : "unknown"; }
static uint32_t passo_read(pid_t pid) { uint32_t v = 0; return kernel_proc_copyout(pid, PASSO_AT, &v, 4) ? 0 : v; }
static void passo_mark(pid_t pid, int on) {
  g_passo_ours = on;
  if (!on) { remove(PASSO_OURS); return; }
  FILE *m = fopen(PASSO_OURS, "w"); if (m) { fprintf(m, "%d\n", (int)pid); fclose(m); } }
/* on = the wanted state. Writes only over one of the two known values, and the original only where the measured one is ours. */
static void passo_set(pid_t pid, FILE *f, int t, int on, const char *why) {
  static int told = -1; static uint32_t told_v, nback;
  if (g_passo_ours < 0) { int p = 0; FILE *m = fopen(PASSO_OURS, "r"); if (m) { if (fscanf(m, "%d", &p) != 1) p = 0; fclose(m); } g_passo_ours = p && p == (int)pid; }
  uint32_t v = 0, n = 0; if (kernel_proc_copyout(pid, PASSO_AT, &v, 4)) return;
  if (v != PASSO_STOCK && v != PASSO_MED) {
    if (g_passo_ours) passo_mark(pid, 0);
    if (on && (told != 1 || told_v != v)) { told = 1; told_v = v; fprintf(f, "t=%d passo_jogo: unknown value %08x (another patch or another game option): not touching it\n", t, v); }
    return; }
  if (on && v == PASSO_MED) { if (!g_passo_ours && told != 2) { told = 2; fprintf(f, "t=%d passo_jogo=1: the step was already measured by another patch: nothing to do, we will not give it back\n", t); } return; }
  if (!on && (v == PASSO_STOCK || !g_passo_ours)) { if (g_passo_ours) passo_mark(pid, 0); return; }
  if (on && g_passo_ours && ++nback > 5 && nback % 60) { n = PASSO_MED; kernel_proc_copyin(pid, &n, PASSO_AT, 4); return; }   /* the game keeps putting it back: do not fill the log */
  int was = g_passo_ours; if (on) passo_mark(pid, 1);   /* marked before the write: never ours without the mark */
  n = on ? PASSO_MED : PASSO_STOCK; int rc = kernel_proc_copyin(pid, &n, PASSO_AT, 4); uint32_t d = passo_read(pid);
  if (!on && d == PASSO_STOCK) passo_mark(pid, 0);
  told = 0;
  fprintf(f, "t=%d passo_jogo: %08x (%s) -> %08x (%s) rc=%d, %s%s\n", t, v, passo_name(v), d, passo_name(d), rc, why, on && was ? " [the game had put the original back]" : ""); }
static void passo_tick(pid_t pid, FILE *f, int t, const struct mh_state *s) {   /* once per loop turn */
  int key = tune_num("passo_jogo", 0.0f) >= 0.5f, run = g_set.fg && s->stage == 5 && !s->req_stop;
  passo_set(pid, f, t, key && run, key ? (run ? "key 1" : "frame gen Off") : "key 0"); }
