#ifndef LPZ_SHELL_FLAGS_H
#define LPZ_SHELL_FLAGS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

typedef intptr_t lpz_ef_t;
int sceKernelOpenEventFlag(lpz_ef_t *ef, const char *name);
int sceKernelPollEventFlag(lpz_ef_t ef, uint64_t bits, unsigned mode, uint64_t *result);
int sceKernelCloseEventFlag(lpz_ef_t ef);

enum { LPZ_FOCUS, LPZ_SYSTEM_STATE, LPZ_SYSTEM_STATUS, LPZ_FLAG_COUNT };
#define LPZ_REATTACH "/data/lpz/reattach_pid"
#define LPZ_REATTACH_TMP "/data/lpz/reattach_pid.tmp"
#define LPZ_FLIP_HOOK (0x400000 + 0x852213b)
static const uint8_t lpz_flip_original[5] = {0xe8, 0xd0, 0x70, 0xa4, 0x00};

struct lpz_shell_flags {
  lpz_ef_t handles[LPZ_FLAG_COUNT];
  unsigned opened;
};

struct lpz_shell_state {
  uint32_t focus;
  uint16_t state;
  uint64_t status;
  unsigned valid;
};

static uint64_t lpz_monotonic_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void lpz_shell_open(struct lpz_shell_flags *flags, FILE *log, uint32_t app_id) {
  static const char *const names[] = {
    "SceShellCoreUtilAppFocus", "SceSystemStateMgrInfo", "SceSystemStateMgrStatus",
  };
  int rc[LPZ_FLAG_COUNT];
  for (unsigned i = 0; i < LPZ_FLAG_COUNT; i++) {
    rc[i] = sceKernelOpenEventFlag(&flags->handles[i], names[i]);
    if (!rc[i]) flags->opened |= 1u << i;
  }
  if (log) fprintf(log, "[rest] flags: app_id=%#x focus=%#x info=%#x status=%#x\n",
                   app_id, (unsigned)rc[0], (unsigned)rc[1], (unsigned)rc[2]);
}

static inline void lpz_shell_close(struct lpz_shell_flags *flags) {
  for (unsigned i = 0; i < LPZ_FLAG_COUNT; i++)
    if (flags->opened & (1u << i)) sceKernelCloseEventFlag(flags->handles[i]);
  flags->opened = 0;
}

static struct lpz_shell_state lpz_shell_read(const struct lpz_shell_flags *flags) {
  struct lpz_shell_state state = {0};
  uint64_t value[LPZ_FLAG_COUNT] = {0};
  for (unsigned i = 0; i < LPZ_FLAG_COUNT; i++) {
    if (!(flags->opened & (1u << i))) continue;
    int rc = sceKernelPollEventFlag(flags->handles[i], UINT64_MAX, 2u, &value[i]);
    if (!rc) state.valid |= 1u << i;
    else if (i != LPZ_SYSTEM_STATE && (uint32_t)rc == 0x80020010u) {
      value[i] = 0;
      state.valid |= 1u << i;
    }
  }
  state.focus = (uint32_t)value[LPZ_FOCUS];
  state.state = (uint16_t)value[LPZ_SYSTEM_STATE];
  state.status = value[LPZ_SYSTEM_STATUS];
  return state;
}

static int lpz_shell_working(struct lpz_shell_state state) {
  unsigned system = (1u << LPZ_SYSTEM_STATE) | (1u << LPZ_SYSTEM_STATUS);
  return (state.valid & system) == system && state.state == 1000 &&
         !(state.status & (UINT64_C(0x200000) | UINT64_C(0x400) | UINT64_C(0x100) | UINT64_C(0x200)));
}

static int lpz_shell_focused(struct lpz_shell_state state, uint32_t app_id) {
  return app_id && (state.valid & (1u << LPZ_FOCUS)) && state.focus == app_id;
}

static int lpz_reattach_ready(int pid) {
  int marked = 0;
  FILE *file = fopen(LPZ_REATTACH, "r");
  if (!file) return 0;
  int ok = fscanf(file, "%d", &marked) == 1 && marked == pid;
  fclose(file);
  return ok;
}

#endif
