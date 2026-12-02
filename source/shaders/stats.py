"""Static cost of a compiled shader from its RADV dump (out/NAME.txt): peak VGPR, SGPR, texture/buffer reads, code size.

    python3 stats.py out/vg_guard.txt [--vgpr-budget 80]

Peak registers decide how many waves an RDNA2 SIMD keeps in flight (1024 VGPRs per SIMD lane in wave32, at most 16 waves):
fewer waves hide less memory latency, and every pixel of the pass pays, not only the ones on the expensive branch.
Texture reads (static sites in the code) are the other cost: console p22's Sharp Guard (80 VGPRs, ~333 read sites) cost
4.3-5.2 ms a frame; v1.2's Guard is 64 VGPRs and ~226 sites. Exit code 1 above the VGPR budget.
"""
import os, re, sys
p = sys.argv[1]
budget = int(sys.argv[sys.argv.index('--vgpr-budget') + 1]) if '--vgpr-budget' in sys.argv else 80
txt = open(p, encoding='utf-8', errors='replace').read()
dis = txt.split('disasm:', 1)[1] if 'disasm:' in txt else txt
v = [int(b or a) for a, b in re.findall(r'\bv\[?(\d+)(?::(\d+))?\]?', dis)]
sg = [int(b or a) for a, b in re.findall(r'\bs\[?(\d+)(?::(\d+))?\]?', dis)]
vg = max(v) + 1 if v else 0
alloc = -(-vg // 8) * 8                                   # VGPRs are allocated in blocks of 8 (wave32)
waves = min(16, 1024 // alloc) if alloc else 16
tex = len(re.findall(r'^\s*image_(?:sample|load|gather)', dis, re.M))
buf = len(re.findall(r'^\s*(?:buffer|global)_load', dis, re.M))
code = sum(len(m.split()) * 4 for m in re.findall(r';\s*((?:[0-9a-f]{8}\s*)+)$', dis, re.M))
name = os.path.basename(p).rsplit('.', 1)[0]
warn = vg > budget
print('%-14s VGPR %3d (%2d waves/SIMD)  SGPR %3d  texture reads %3d  buffer reads %3d  code %5d B%s'
      % (name, vg, waves, (max(sg) + 1) if sg else 0, tex, buf, code, '   WARN: over %d VGPRs' % budget if warn else ''))
sys.exit(1 if warn else 0)
