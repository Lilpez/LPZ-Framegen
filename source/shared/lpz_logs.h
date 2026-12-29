// SPDX-License-Identifier: GPL-3.0-or-later
/* (RC21d) /data/lpz/logs, the files a player can send:
 *  - LPZ_latest.txt   this session (the same file as /data/lpz/LPZ_LOG.txt: hard link, or symbolic link if the disk refuses it);
 *  - LPZ_previous.txt the session before, whole, swapped only when the launcher starts (same file as LPZ_LOG_prev.txt);
 *  - LPZ_report.txt   summary + the end of both (written by the frame generation, at most ~200 KB; also what "Report a problem" sends).
 * Size: past 3 MB the log keeps its first 256 KB and its last 1 MB, in place (the previous session is never pushed out). */
#ifndef LPZ_LOGS_H
#define LPZ_LOGS_H
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef LPZ_DIR
#define LPZ_DIR "/data/lpz"
#endif
#define LOG_MAIN LPZ_DIR "/LPZ_LOG.txt"
#define LOG_PREV LPZ_DIR "/LPZ_LOG_prev.txt"
#define LOG_REPORT LPZ_DIR "/logs/LPZ_report.txt"
#define LOG_MAX (3L << 20)
#define LOG_HEAD (256L << 10)
#define LOG_TAIL (1L << 20)
static int lpz_log_one(const char *src, const char *rel, const char *dst) {   /* 0 no source, 1 hard link, 2 symbolic link, -1 failed */
  struct stat a, b; if (stat(src, &a)) { remove(dst); return 0; }
  if (!stat(dst, &b) && a.st_ino == b.st_ino && a.st_dev == b.st_dev) return 1;
  remove(dst); if (!link(src, dst)) return 1; return symlink(rel, dst) ? -1 : 2;
}
/* 1 = this end of a log is the one of a session that ended normally (the second line: logs written before 2.0.0-*.6, in Portuguese) */
static inline int lpz_log_closed(const char *p) {
  return strstr(p, "game closed") || strstr(p, "game closing") || strstr(p, "hook given back") || strstr(p, "controller given back") ||
         strstr(p, "jogo fechou") || strstr(p, "jogo fechando") || strstr(p, "devolvido"); }
static int lpz_logs_link(void) {
  mkdir(LPZ_DIR "/logs", 0777);
  int p = lpz_log_one(LOG_PREV, "../LPZ_LOG_prev.txt", LPZ_DIR "/logs/LPZ_previous.txt");
  int l = lpz_log_one(LOG_MAIN, "../LPZ_LOG.txt", LPZ_DIR "/logs/LPZ_latest.txt");
  return l < 0 || p < 0 ? -1 : l;
}
/* Every writer opens the log in append mode, so it can shrink under them. The tail is copied before the cut: a crash in the middle
 * leaves the file complete. */
static int lpz_log_trim(void) {
  struct stat st; int fd = open(LOG_MAIN, O_RDWR); if (fd < 0) return 0;
  int ok = 0; char *b = NULL;
  if (!fstat(fd, &st) && st.st_size > LOG_MAX && (b = malloc(LOG_TAIL))) {
    static const char mk[] = "\n===== (log cut here: it went over 3 MB, the start and the last 1 MB stay) =====\n";
    ssize_t n = pread(fd, b, LOG_TAIL, st.st_size - LOG_TAIL);
    if (n > 0) { char *s = memchr(b, '\n', (size_t)n); size_t sk = s ? (size_t)(s - b) + 1 : 0; size_t m = (size_t)n - sk;
      if (pwrite(fd, mk, sizeof mk - 1, LOG_HEAD) == (ssize_t)sizeof mk - 1 && pwrite(fd, b + sk, m, LOG_HEAD + (off_t)sizeof mk - 1) == (ssize_t)m)
        ok = !ftruncate(fd, LOG_HEAD + (off_t)sizeof mk - 1 + (off_t)m); } }
  free(b); close(fd); return ok;
}
#endif
