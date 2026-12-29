// SPDX-License-Identifier: GPL-3.0-or-later
/* Running next to Leonida Enhanced Edition (github.com/lowbit/leonida-enhanced-edition, GPL-3.0). Its COMPATIBILITY.md lists every place
 * it uses in the game. What LPZ does about it:
 *  - frame rate and 120 Hz: frame generation needs the game's own 30 FPS and its own way to open the screen. Leonida leaves both to another
 *    mod when it finds that mod's bytes in one of the frame rate places, so boot3 writes the same instruction there in another encoding
 *    (GB_RATE_SITE, leonida_claim_rate). The game does exactly what it did before.
 *  - memory: the in-game code sits in the gaps Leonida leaves free and the state in a page of its own (GB_BLOB_*, GB_OWN_VA).
 *    tools/test/check_leonida.py checks this on every build. */
#ifndef LPZ_LEONIDA_H
#define LPZ_LEONIDA_H
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "game_build.h"
#define LEONIDA_DIR "/data/leonida-ee"
static inline int leonida_installed(void) { return !access(LEONIDA_DIR, F_OK); }   /* it has run on this console at least once */
/* mov eax,[r14+0x204] in the game's frame rate setup. The REX.X bit has no meaning in this form: 41 and 43 are the same instruction. */
static const uint8_t RATE_GAME[7] = {0x41, 0x8b, 0x86, 0x04, 0x02, 0x00, 0x00}, RATE_LPZ[7] = {0x43, 0x8b, 0x86, 0x04, 0x02, 0x00, 0x00};
enum { RATE_NOT_LOADED = 0, RATE_CLAIMED = 1, RATE_FOREIGN = -1, RATE_FAILED = -2 };
#endif
