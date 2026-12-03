/* Optional controller-focus monitor. ShellUI can take focus before the game is
 * suspended, so the process-state check alone does not stop generated work. */
#pragma once
#include "focus_log.h"

int sceLncUtilGetAppIdOfRunningBigApp(void);
struct focus_watch {
  char *buf;
  size_t cap;
  uint32_t appid, last_focus;
  int paused, history_rotated;
};

static int focus_watch_read(struct focus_watch *w, uint32_t *focus) {
  size_t n = w->cap;
  if (sysctlbyname("kern.msgbuf", w->buf, &n, NULL, 0) || n > w->cap) return -1;
  return focus_last_controller(w->buf, n, focus) ? 1 : 0;
}

static int focus_watch_init(struct focus_watch *w, FILE *f) {
  memset(w, 0, sizeof *w);
  int id = sceLncUtilGetAppIdOfRunningBigApp();
  size_t n = 0;
  if (id <= 0 || sysctlbyname("kern.msgbuf", NULL, &n, NULL, 0) ||
      n < 1024 || n > 1024 * 1024) {
    fprintf(f, "focus preflight unavailable: game appid=%#x msgbuf=%zu\n", id, n);
    return 0;
  }
  w->appid = (uint32_t)id;
  w->cap = n;
  w->buf = malloc(n);
  uint32_t focus = 0;
  int rc = w->buf ? focus_watch_read(w, &focus) : -1;
  fprintf(f, "focus preflight: game appid=%#x focus=%#x msgbuf=%zu read=%d\n",
          w->appid, focus, n, rc);
  if (rc != 1 || focus != w->appid) { free(w->buf); w->buf = NULL; return 0; }
  w->last_focus = focus;
  return 1;
}

static void focus_watch_tick(struct focus_watch *w, pid_t pid, FILE *f) {
  uint32_t focus = 0;
  int rc = focus_watch_read(w, &focus);
  /* A busy kernel-log ring can evict the last focus line. Keep the last
   * confirmed state until another positive event arrives. */
  if (rc == 0) {
    if (!w->history_rotated) {
      fprintf(f, "focus history rotated: keeping last confirmed focus=%#x pause=%d\n",
              w->last_focus, w->paused);
      w->history_rotated = 1;
    }
    return;
  }
  w->history_rotated = 0;
  int pause = rc != 1 || focus != w->appid;
  if (pause != w->paused) {
    uint32_t value = (uint32_t)pause;
    int wr = kernel_proc_copyin(pid, &value,
        MH_STATE_ADDR + __builtin_offsetof(struct mh_state, focus_pause), sizeof value);
    fprintf(f, "focus transition: game=%#x focus=%#x read=%d pause=%d write=%d\n",
            w->appid, focus, rc, pause, wr);
    fflush(f); fsync(fileno(f));
    if (!wr) w->paused = pause;
  }
  if (rc == 1) w->last_focus = focus;
}
