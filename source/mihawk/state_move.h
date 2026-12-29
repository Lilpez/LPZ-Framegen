/* Copyright (C) 2026 LPZ - SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by main.c after the routines (BLOB, SUB, SUB0); test: tools/test/state_move_host.c */
#pragma once
/* The routines carry the address of struct mh_state as 32-bit constants. Moves them (and the camera address, which is relative to a field of
 * the struct) to the place this session uses. want = how many there are (tools/port_blobs.py counts the same); another number: nothing changes. */
static int state_const(uint8_t *c, size_t len, uint64_t from, uint64_t to, int want, int cam) {
  const uint32_t cf = (uint32_t)(GB_CAM_VA - (from + 0xba8)), ct = (uint32_t)(GB_CAM_VA - (to + 0xba8));
  for (int pass = 0; pass < 2; pass++) { int n = 0, k = 0;
    for (size_t i = 0; i + 4 <= len; i++) { uint32_t v; memcpy(&v, c + i, 4);
      if (v >= from && v < from + 0xF00) { n++; v = (uint32_t)(v - from + to); } else if (cam && v == cf) { k++; v = ct; } else continue;
      if (pass) memcpy(c + i, &v, 4);
      i += 3; }
    if (n != want || k != cam) return -1; }
  return 0; }
static int state_to(uint64_t to) {
  uint64_t from = g_state_va; if (from == to) return 0;
  if (state_const(BLOB, sizeof BLOB, from, to, 278, 1) || state_const(SUB, sizeof SUB, from, to, 5, 0) || state_const(SUB0, sizeof SUB0, from, to, 10, 0)) return -1;
  g_state_va = to; return 0; }
