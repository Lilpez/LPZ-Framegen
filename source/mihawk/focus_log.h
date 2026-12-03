/* Read the most recent positive controller-focus event from kern.msgbuf.
 * The ring is returned in chronological order by this PS5's sysctl. Ignore
 * SetControllerFocus(-1), which is a transient handoff, not a target app. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static int focus_last_controller(const char *buf, size_t len, uint32_t *appid) {
  static const char tag[] = "SetControllerFocus(0x";
  const size_t n = sizeof(tag) - 1;
  int found = 0;
  if (!buf || !appid) return 0;
  for (size_t i = 0; i + n + 9 <= len; ++i) {
    if (buf[i] != 'S' || memcmp(buf + i, tag, n)) continue;
    uint32_t v = 0;
    int valid = buf[i + n + 8] == ')';
    for (size_t j = 0; j < 8 && valid; ++j) {
      unsigned char c = (unsigned char)buf[i + n + j];
      unsigned digit = c >= '0' && c <= '9' ? c - '0' :
                       c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                       c >= 'A' && c <= 'F' ? c - 'A' + 10 : 16;
      if (digit == 16) valid = 0;
      else v = (v << 4) | digit;
    }
    if (valid) { *appid = v; found = 1; }
  }
  return found;
}
