/* (0071, so em build de teste: -DLPZ_REST_TRACE) rastro do modo de repouso. Uma thread do launcher le, a cada 20 ms, os
 * valores crus das flags SceSystemStateMgrInfo/Status, o estado do jogo e a lista de payloads vivos. Grava uma linha em
 * /data/lpz/repouso_trace.txt so quando algo muda (fflush sem fsync; no maximo 256 KiB). Serve para ver em que momento o
 * aviso chega no FW 13.60 em relacao ao SIGSTOP do jogo, e qual payload some (crasha) no repouso ou ao acordar. */
#ifndef LPZ_REST_TRACE_H
#define LPZ_REST_TRACE_H
#ifdef LPZ_REST_TRACE
#include <pthread.h>
#include <time.h>
static pid_t g_rt_gpid = -1;
static int rt_game_stat(void) {   /* a cada 20 ms, so o processo do jogo */
  if (g_rt_gpid <= 0) return -1;
  static union { struct kinfo_proc ki; char raw[4096]; } u; size_t sz = sizeof u;
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, g_rt_gpid};
  if (sysctl(mib, 4, &u, &sz, NULL, 0)) { g_rt_gpid = -1; return -1; }
  return u.ki.ki_stat;
}
static void rt_procs(char *out, size_t n, int *game_stat) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}; size_t sz = 0; out[0] = 0; *game_stat = -1; g_rt_gpid = -1;
  if (sysctl(mib, 4, NULL, &sz, NULL, 0)) return;
  sz += 16384; char *b = malloc(sz); if (!b || sysctl(mib, 4, b, &sz, NULL, 0)) { free(b); return; }
  size_t o = 0;
  for (char *p = b; p < b + sz;) { struct kinfo_proc *k = (struct kinfo_proc *)p; if (k->ki_structsize <= 0) break; p += k->ki_structsize;
    if (!strcmp(k->ki_comm, "eboot.bin")) {
      app_info_t ai; memset(&ai, 0, sizeof ai);
      if (!sceKernelGetAppInfo(k->ki_pid, &ai) && gb_app_ok(&ai, sizeof ai)) { *game_stat = k->ki_stat; g_rt_gpid = k->ki_pid; continue; } }
    /* payloads: filhos do elfldr/init que nao sao do sistema */
    int pl = strstr(k->ki_comm, ".elf") || !strcmp(k->ki_comm, "payload.elf");
    if (!pl || !strncmp(k->ki_comm, "Sce", 3) || strstr(k->ki_comm, "orbis_") || strstr(k->ki_comm, "AgcCompositor") ||
        strstr(k->ki_comm, "fs_cleaner") || strstr(k->ki_comm, "webrtc")) continue;
    int w = snprintf(out + o, n - o, "%d:%s%s ", k->ki_pid, k->ki_comm, k->ki_stat == 4 ? "(stopped)" : "");
    if (w < 0 || (size_t)w >= n - o) break; o += (size_t)w; }
  free(b);
}
static void *rt_thread(void *arg) {
  (void)arg;
  FILE *f = fopen("/data/lpz/repouso_trace.txt", "a"); if (!f) return NULL;
  fprintf(f, "===== rest mode trace (%s) start=%ld opened=%d =====\n", LPZ_VERSION, (long)time(NULL), g_pw_open); fflush(f);
  uint64_t lv[2] = {~0ull, ~0ull}; int lrc[2] = {1, 1}, lgs = -2; char lp[1024] = "", cp[1024]; int tick = 0;
  for (;;) {
    uint64_t v[2] = {0, 0}; int rc[2] = {-1, -1};
    for (int i = 0; i < 2; i++) if (g_pw_open & (1 << i)) rc[i] = sceKernelPollEventFlag(g_pw_ef[i], UINT64_MAX, 2u, &v[i]);
    int gs = -1;
    int procs_now = (tick++ % 25) == 0;   /* lista de processos a cada 0,5 s; as flags a cada 20 ms */
    if (procs_now) rt_procs(cp, sizeof cp, &gs); else gs = rt_game_stat();
    int ch = v[0] != lv[0] || v[1] != lv[1] || rc[0] != lrc[0] || rc[1] != lrc[1] || gs != lgs || (procs_now && strcmp(cp, lp));
    if (ch) {
      struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
      if (ftell(f) < 256 * 1024) {
        fprintf(f, "%ld.%03ld time=%ld info=%#lx(rc %#x) status=%#lx(rc %#x) ok=%d game_stat=%d payloads=%s\n", (long)ts.tv_sec, ts.tv_nsec / 1000000,
                (long)time(NULL), (unsigned long)v[0], (unsigned)rc[0], (unsigned long)v[1], (unsigned)rc[1], lpz_power_ok(), gs, procs_now ? cp : "(=)");
        fflush(f); }
      lv[0] = v[0]; lv[1] = v[1]; lrc[0] = rc[0]; lrc[1] = rc[1]; lgs = gs; if (procs_now) strcpy(lp, cp);
    }
    usleep(20000);
  }
  return NULL;
}
static void lpz_rest_trace_start(void) { pthread_t th; pthread_create(&th, NULL, rt_thread, NULL); }
#else
static void lpz_rest_trace_start(void) {}
#endif
#endif
