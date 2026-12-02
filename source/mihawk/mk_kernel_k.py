"""(0021) gera um <nome>_k.h para o injetor trocar um kernel dos pacotes ja gerados pelo novo (como o contador da 0019):
codigo (.bin), rsrc1/rsrc2 (do .cache do RADV) e as palavras com s_movk_i32 0x8000 (parte alta do endereco).
Uso: python mk_kernel_k.py <pasta com .bin/.cache/.txt> <nome> <PREFIXO> <saida.h>
     ex.: python mk_kernel_k.py ../vg/out vg_guard GDK guard_k.h"""
import struct, re, os, sys
src, name, P, out = sys.argv[1:5]
code = open(os.path.join(src, name + '.bin'), 'rb').read()
d = open(os.path.join(src, name + '.cache'), 'rb').read()
i = d.find(code[:32]); assert i > 0
w = lambda o: struct.unpack_from('<I', d, o + i - 1320)[0]
r1, r2 = w(0xcc), w(0xd0)
assert not (r2 & 1), 'usa scratch: ' + hex(r2)
dis = open(os.path.join(src, name + '.txt')).read().split('disasm:', 1)[1]
assert 'repeated' not in dis or True
hi, idx = [], 0
for line in dis.splitlines():
    m = re.search(r';\s*([0-9a-f]{8}(?:\s+[0-9a-f]{8})*)\s*$', line)
    rep = re.search(r'\(then repeated (\d+) times\)', line)
    if rep: idx += int(rep.group(1)) * last; continue
    if not m: continue
    if re.search(r's_movk_i32 s\d+, 0x8000\b', line): hi.append(idx)
    last = len(m.group(1).split()); idx += last
    if 's_endpgm' in line: break
assert idx * 4 == len(code), (idx * 4, len(code))
ws = struct.unpack('<%dI' % (len(code) // 4), code)
for j in hi: assert ws[j] & 0xffff == 0x8000
with open(out, 'w', newline='\n') as f:
    f.write('/* gerado por mk_kernel_k.py - nao editar (%s) */\n#pragma once\n#include <stdint.h>\n' % name)
    f.write('#define %s_R1 %#x\n#define %s_R2 %#x\n' % (P, r1, P, r2))
    f.write('static const uint16_t %s_HI[] = {%s};\n' % (P, ', '.join(map(str, hi)) or '0xffff'))
    f.write('static const uint32_t %s_CODE[%d] = {\n' % (P, len(ws)) + ''.join('  ' + ', '.join('%#010x' % x for x in ws[k:k + 8]) + ',\n' for k in range(0, len(ws), 8)) + '};\n')
print(name, len(code), 'bytes', hex(r1), hex(r2), 'hi', hi)
