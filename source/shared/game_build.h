// SPDX-License-Identifier: GPL-3.0-or-later
/* Everything that depends on the game's executable, in one place.
 *
 *   -DLPZ_GAME=1003   GTA VI 01.003.001
 *   -DLPZ_GAME=1002   GTA VI 01.002.001 (the version upstream LPZ v2.0 was made for)
 *
 * Offsets (GB_*) are relative to the load address 0x400000 unless the name ends in _VA. One ELF serves one game version; the start-up
 * checks (original bytes of every patched place) refuse the other one without writing anything.
 *
 * Sources of the 01.003.001 column:
 *   [B] Booskazed, issue #127 of Lilpez/LPZ-Framegen (GPL-3.0; reported as running on a base PS5, 01.003.001 PPSA01547)
 *   [V] ViceTuner, src/core/build_profile.c and patch_data.h (GPL-3.0)
 *   [D] derived here: the whole block moved by one constant distance that [B]/[V] fix on both sides. These are checked at run time
 *       before use (gb_stub_ok below, original bytes in boot3).
 */
#pragma once
#include <stdint.h>
#include <string.h>
#ifndef LPZ_GAME
#define LPZ_GAME 1002
#endif

/* Same game, one executable per version: the title only changes with the region / edition. */
/* info = what sceKernelGetAppInfo filled in. The ID is not where the app_info_t of this code says: on a console (fw 9.00) title_id held only
 * "01547", "PPSA" is in the 4 bytes before it. So the digits are looked for in the whole structure (upstream compared "38500" only), and a
 * PS4 title with the same digits is left out. */
static inline int gb_app_ok(const void *info, unsigned long len) {
  static const char T[][6] = {"01547", "38500", "29660"};
  const char *b = (const char *)info;
  for (unsigned long i = 0; i + 5 <= len; i++) for (unsigned k = 0; k < sizeof T / sizeof T[0]; k++)
    if (!memcmp(b + i, T[k], 5) && !(i >= 4 && !memcmp(b + i - 4, "CUSA", 4))) return 1;
  return 0;
}

#if LPZ_GAME == 1003
#define GB_NAME          "01.003.001"
/* mihawk */
#define GB_FLIP_HOOK     0x8496eebu        /* [B] call sceVideoOutSubmitFlip wrapper */
#define GB_FLIP_ORIG     {0xe8, 0x10, 0x23, 0xa3, 0x00}
#define GB_STATE_VA      0xEAE1DC0ULL      /* [B] struct mh_state: unused tail of the last bss page */
#define GB_CAM_VA        0xDB427B0ULL      /* [B] game camera (right, forward, up, position) */
#define GB_CAMDIR_VA     0xEAE2D00ULL      /* [B] camera state; +0x38 = director */
#define GB_DISP_BUF0     0xE2DB4A0u        /* [B] display buffer table, 32 bytes per entry */
#define GB_DISP_RESET    0xE2DA3C0u        /* [B] */
#define GB_DISP_FMT      0xE6D81B4u        /* [D] 24 = HDR, 28 = SDR */
#define GB_DISP_AUX      0xE6D81CCu        /* [D] 1 = the game opens the 2nd video output */
#define GB_OUT_W         0xE6D81A4u        /* [B] swapchain size */
#define GB_OUT_H         0xE6D81A8u
#define GB_MODE_K        0x9a09380u        /* [B] {3840,2160,60,1} */
#define GB_CAVE_STATE    0xE6E2F80u        /* [B] record of the 3rd-buffer routine, 0x80 bytes */
#define GB_GOT_SUBMIT    0xa347578u        /* [B] sceAgcDriverSubmitDcb */
#define GB_GOT_ACB       0xa347580u        /* [B] sceAgcDriverSubmitAcb */
#define GB_GOT_SHR       0xa347660u        /* [B] sceAgcCbSetShRegisterRangeDirect */
#define GB_GOT_SETFLIP   0xa3477b8u        /* [B] */
#define GB_GOT_PAD       0xa346878u        /* [V] scePadReadState */
#define GB_GOT_RATE      0xa346bb0u        /* [D] sceVideoOutSetFlipRate; compared with the system function before use */
#define GB_TAA_ACTIVE    0xb32ed18u        /* [B] */
#define GB_TAA_VT        0xa2a85d0u        /* [B] */
#define GB_TAA_APPLY     0x61f9980u        /* [B] */
#define GB_PASSO         0xab01fe0u        /* [V] minimum time step */
#define GB_PAUSE_UI      0xe68bc48u        /* [D] diagnostic only */
/* boot3 */
/* In-game code, next to other mods: the end of the last code page is free in the game, but Leonida Enhanced Edition uses parts of it
 * (its COMPATIBILITY.md). The routine is cut between two functions and lies in two gaps that Leonida leaves free. */
#define GB_BLOB_CUT      0xae0u            /* = BLOB_PAD_OFF */
#define GB_BLOB_A_RVA    0x8ecabc0u        /* 0..CUT; free: 0x8ecabba..0x8ecb700 */
#define GB_BLOB_B_RVA    0x8ec9380u        /* CUT..end; free: 0x8ec9380..0x8eca220 */
#define GB_OWN_VA        0xEC80000ULL      /* one page mapped into the game by the 3rd-buffer routine: struct mh_state. Above Leonida's block */
#define GB_RATE_SITE     0x3fc24f1u        /* [Leonida] frame rate setup, see shared/leonida.h */
#define GB_HEAP_IMM      0x3c977c0u        /* [V] */
#define GB_HEAP_CREATED  0xe2ee5a0u        /* [V] */
#define GB_POOL_RVAS     {0x806e3bu, 0xc41dd8u, 0xc42009u, 0x63b8558u, 0x66c1db2u, 0x83f7794u, 0x83f7b84u, 0x84b84b4u, 0x8a6d8ccu, 0x8a6df48u}   /* [V] */
#define GB_REG_HOOK      0x8492e85u        /* [D] call sceVideoOutRegisterBuffers2, main output */
#define GB_REG_ORIG      {0xe8, 0x46, 0x4a, 0xa3, 0x00}
#define GB_STUB_REG2     0x8ec78d0u        /* [D] import stubs: jmp [rip+slot] */
/* This version imports one function more than 01.002.001, somewhere before the pad function (import 235, it was 234), so the place of the
 * three memory functions is not known. The values are only placeholders in the 3rd-buffer routine: boot3 looks the functions up by name
 * in the running game and writes their addresses there. */
#define GB_IMPORTS_BY_NAME 1
#define GB_STUB_ALLOC    0x8ec69e0u        /* placeholder: sceKernelAllocateDirectMemory */
#define GB_STUB_DMSIZE   0x8ec69f0u        /* placeholder: sceKernelGetDirectMemorySize */
#define GB_STUB_MAP      0x8ec6a00u        /* placeholder: sceKernelMapDirectMemory */
#define GB_STUB_PAD      0x8ec7380u        /* [V] stub of the slot GB_GOT_PAD: 16 bytes per stub, 8 per slot */
#define GB_RES_FN        0x61f98e0u        /* [B][V] TAA2U::Update */
#define GB_MB_RVA0       0x3f53ac2u        /* [B] motion blur */
#define GB_MB_RVA1       0x63d20f6u
/* No known counterpart in this version: left out instead of guessed */
#define GB_HAS_SMALL_OUTPUT 0              /* native 1440p / 1080p output */
#define GB_HAS_VIGNETTE     0
#define GB_HAS_FOV          0              /* wider field of view for XRS */
#define GB_HAS_CLOSE_FIX    0              /* fixed by the game itself */
#define GB_HAS_DIAG_RVAS    0              /* sun shadow factor and UI roots (log only) */
/* zeroed end of the last code page: the injected routine lives here. The pages are execute-only for the game; sub.c was
 * reported not to work there and goes to the .eh_frame cave [B] */
#define GB_PAD_RVA       0x8ec9300u
#define GB_PAD_END       0x8ecc000u
#define GB_PAD_IS_TEXT   1

#elif LPZ_GAME == 1002
#define GB_NAME          "01.002.001"
#define GB_FLIP_HOOK     0x852213bu
#define GB_FLIP_ORIG     {0xe8, 0xd0, 0x70, 0xa4, 0x00}
#define GB_STATE_VA      0xE086000ULL      /* a free bss page (other payloads use it only from +0xF00 on); map by Kuri - LPZ */
#define GB_CAM_VA        0xDC26970ULL
#define GB_CAMDIR_VA     0xEBC6D00ULL
#define GB_DISP_BUF0     0xE3BEE20u
#define GB_DISP_RESET    0xE3BDD40u
#define GB_DISP_FMT      0xE7BBA94u
#define GB_DISP_AUX      0xE7BBAACu
#define GB_OUT_W         0xe7bba84u
#define GB_OUT_H         0xe7bba88u
#define GB_MODE_K        0x9aaacc0u
#define GB_CAVE_STATE    0xE7C6F80u
#define GB_GOT_SUBMIT    0xa3eb480u
#define GB_GOT_ACB       0xa3eb488u
#define GB_GOT_SHR       0xa3eb568u
#define GB_GOT_SETFLIP   0xa3eb6c0u
#define GB_GOT_PAD       0xa3ea780u
#define GB_GOT_RATE      0xa3eaab8u
#define GB_TAA_ACTIVE    0xb3d2138u
#define GB_TAA_VT        0xa34c4e0u
#define GB_TAA_APPLY     0x62eae60u
#define GB_PASSO         0xabab4a0u
#define GB_PAUSE_UI      0xe76f518u
#define GB_RATE_SITE     0x40d2be1u
#define GB_HEAP_IMM      0x3e0fb70u
#define GB_HEAP_CREATED  0xe3d1f20u
#define GB_POOL_RVAS     {0xc7a3e1u, 0xc7a627u, 0x148f3b7u, 0x64a230eu, 0x67a2cf2u, 0x8480de4u, 0x84811d7u, 0x85443a4u, 0x8b032ecu, 0x8b03968u}
#define GB_REG_HOOK      0x851e0d5u
#define GB_REG_ORIG      {0xe8, 0x06, 0x98, 0xa4, 0x00}
#define GB_STUB_REG2     0x8f678e0u
#define GB_IMPORTS_BY_NAME 0
#define GB_STUB_ALLOC    0x8f669f0u
#define GB_STUB_DMSIZE   0x8f66a00u
#define GB_STUB_MAP      0x8f66a10u
#define GB_STUB_PAD      0x8f67390u
#define GB_RES_FN        0x62eadc0u
#define GB_MB_RVA0       0x4067792u
#define GB_MB_RVA1       0x64bbf36u
#define GB_HAS_SMALL_OUTPUT 1
#define GB_HAS_VIGNETTE     1
#define GB_HAS_FOV          1
#define GB_HAS_CLOSE_FIX    1
#define GB_HAS_DIAG_RVAS    1
#define GB_PAD_RVA       0x9ec8ec0u        /* zeroed end of the read-only segment */
#define GB_PAD_END       0x9ecc000u
#define GB_PAD_IS_TEXT   0
#else
#error "LPZ_GAME: 1002 (01.002.001) or 1003 (01.003.001)"
#endif

/* TAA2U::Update as shipped: vbroadcastss xmm0,[rip+k] / vmovlps [rdi+0x90],xmm0 / ret. The distance to k (bytes 5..8) moves with every
 * build; the place is accepted when k really is the game's 2/3. */
static inline int gb_res_shape(const uint8_t c[18]) {
  static const uint8_t A[5] = {0xc4, 0xe2, 0x79, 0x18, 0x05}, B[9] = {0xc5, 0xf8, 0x13, 0x87, 0x90, 0x00, 0x00, 0x00, 0xc3};
  return !memcmp(c, A, 5) && !memcmp(c + 9, B, 9);
}
static inline uint64_t gb_res_k_rva(const uint8_t c[18]) { int32_t d; memcpy(&d, c + 5, 4); return (uint64_t)((int64_t)GB_RES_FN + 9 + d); }

/* An import stub is `jmp qword [rip+d]` (ff 25) through its slot; stub n uses slot n, so the stub of the pad function fixes the slot of all
 * the others. code = the first 6 bytes at stub_rva. */
static inline uint32_t gb_stub_slot(uint32_t stub_rva) { return (uint32_t)((int32_t)GB_GOT_PAD + ((int32_t)stub_rva - (int32_t)GB_STUB_PAD) / 2); }
static inline int gb_stub_ok(uint32_t stub_rva, const uint8_t code[6]) {
  int32_t d; memcpy(&d, code + 2, 4);
  return code[0] == 0xff && code[1] == 0x25 && (uint32_t)((int32_t)stub_rva + 6 + d) == gb_stub_slot(stub_rva);
}
