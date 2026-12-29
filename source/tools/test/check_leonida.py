#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""LPZ next to Leonida Enhanced Edition (github.com/lowbit/leonida-enhanced-edition) on game 01.003.001: none of the memory that LPZ takes
may lie in the free places that Leonida 3.3.0 lists as its own in COMPATIBILITY.md ("Memory"). Offsets are relative to the load address."""
import os, re, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
sys.path.insert(0, os.path.join(ROOT, 'boot3'))
from mkcave3 import tables
T, B = tables()[1003], 0x400000
LEONIDA = [
    (0x8EC92E0, 0x8EC9380, 'First Person'), (0x8ECA220, 0x8ECA26C, 'Ultrawide'), (0x8ECA270, 0x8ECA39E, 'FOV'), (0x8ECBFA8, 0x8ECBFF8, 'FOV'),
    (0x8ECA400, 0x8ECA4F0, '120 Hz'), (0x8ECA500, 0x8ECA580, 'Own block loader'), (0x8ECAB60, 0x8ECABBA, 'No Criminal Profile'),
    (0x8ECB700, 0x8ECB744, 'Custom Radio'), (0x8ECB780, 0x8ECB880, 'Custom Radio'), (0x8ECBF00, 0x8ECBF5A, 'No Bloom'),
    (0xE6E1E00, 0xE6E1E18, 'Own block'), (0xE6E1F00, 0xE6E1FD0, 'LEONIDA tabs'), (0xE6E3020, 0xE6E30F0, 'LEONIDA tabs'),
    (0xE6E3380, 0xE6E3450, 'LEONIDA tabs'), (0xE6E3500, 0xE6E3BE8, 'LEONIDA tabs'), (0xE6E3F20, 0xE6E3F30, 'LEONIDA tabs'),
    (0xE6E2000, 0xE6E2B00, 'Custom Radio'), (0xE6E2CC0, 0xE6E2F60, 'Custom Radio'), (0xE6E3180, 0xE6E3200, 'Custom Radio'),
    (0xE6E3E00, 0xE6E3E80, 'Freecam'), (0xE6E3E80, 0xE6E3EC0, '120 Hz'), (0xE6E3F80, 0xE6E3F90, 'FOV'), (0xE800000, 0xE840000, 'Own block')]
def size(name, sym):
    return int(re.search(r'\b%s\[(\d+)\]' % sym, open(os.path.join(ROOT, 'mihawk', name)).read()).group(1))
blob = size('blob_bin_1003.h', 'BLOB')
ours = [('3rd-buffer record', T['GB_CAVE_STATE'], 0x80)]
if 'GB_BLOB_CUT' in T:
    ours += [('in-game code, part 1', T['GB_BLOB_A_RVA'], T['GB_BLOB_CUT']), ('in-game code, part 2', T['GB_BLOB_B_RVA'], blob - T['GB_BLOB_CUT']),
             ('state', T['GB_OWN_VA'] - B, 0x4000)]
else: ours += [('in-game code', T['GB_PAD_RVA'], blob), ('state', T['GB_STATE_VA'] - B, 0xF00)]
bad = 0
for n, a, l in ours:
    hit = [w for s, e, w in LEONIDA if a < e and s < a + l]; bad += len(hit)
    print('%-22s %#x..%#x %s' % (n, a, a + l, 'OVERLAPS ' + ', '.join(hit) if hit else 'ok'))
sys.exit('%d overlaps' % bad if bad else 0)
