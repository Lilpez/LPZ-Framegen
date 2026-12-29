// SPDX-License-Identifier: GPL-3.0-or-later
/* cd here; clang -w -DLPZ_GAME=1003 -o /tmp/s state_move_host.c && /tmp/s : moves the state address of the shipped routines there and back */
#include <stdio.h>
#include <string.h>
#define LPZ_INJECTOR 1
#include "../../mihawk/state.h"
#include "../../mihawk/blob_bin_1003.h"
#include "../../mihawk/sub_bin_1003.h"
#include "../../mihawk/sub0_bin_1003.h"
#include "../../mihawk/state_move.h"
static int left(const uint8_t *c, size_t n, uint64_t at) { int k = 0; for (size_t i = 0; i + 4 <= n; i++) { uint32_t v; memcpy(&v, c + i, 4); k += v >= at && v < at + 0xF00; } return k; }
int main(void) {
  static uint8_t b[sizeof BLOB]; memcpy(b, BLOB, sizeof b); uint32_t cam = (uint32_t)(GB_CAM_VA - (GB_OWN_VA + 0xba8)); int fail = 0;
  fail |= state_to(GB_OWN_VA) || g_state_va != GB_OWN_VA;
  fail |= left(BLOB, sizeof BLOB, GB_STATE_VA) || left(BLOB, sizeof BLOB, GB_OWN_VA) != 278 || left(SUB, sizeof SUB, GB_OWN_VA) != 5 || left(SUB0, sizeof SUB0, GB_OWN_VA) != 10;
  fail |= !memmem(BLOB, sizeof BLOB, &cam, 4);
  int d = 0; for (size_t i = 0; i < sizeof b; i++) d += b[i] != BLOB[i];
  fail |= state_to(GB_STATE_VA) || memcmp(b, BLOB, sizeof b);
  BLOB[0x20] ^= 0; uint8_t *p = memmem(BLOB, sizeof BLOB, &(uint32_t){(uint32_t)GB_STATE_VA}, 4); if (p) { p[3] ^= 0x40; memcpy(b, BLOB, sizeof b); fail |= !state_to(GB_OWN_VA) || memcmp(b, BLOB, sizeof b); }   /* one missing: nothing changes */
  printf(fail ? "FAILED\n" : "ALL OK (%d bytes changed)\n", d); return fail; }
