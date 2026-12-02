"""(0019) gera overlay_k.h: o codigo do contador (overlay.bin), rsrc1/rsrc2 do cache do RADV e as palavras com o
s_movk_i32 0x8000 (parte alta do endereco, trocada na hora como no hipatch do pacote). O injetor usa isso para trocar o
contador dos pacotes lossless.pack ja gerados pelo novo, sem o jogador precisar gerar o pacote de novo."""
import struct, re, os
H = os.path.dirname(os.path.abspath(__file__))
code = open(os.path.join(H, 'overlay.bin'), 'rb').read()
d = open(os.path.join(H, 'overlay.cache'), 'rb').read()
i = d.find(code[:32]); assert i > 0
w = lambda o: struct.unpack_from('<I', d, o + i - 1320)[0]
r1, r2 = w(0xcc), w(0xd0)
assert (r2 >> 1) & 31 == 6 and not (r2 & 1), hex(r2)          # user SGPRs: 0, 0, tabela + 3 push; sem scratch
dis = open(os.path.join(H, 'overlay.txt')).read().split('disasm:', 1)[1]
hi, idx = [], 0
for line in dis.splitlines():
    m = re.search(r';\s*([0-9a-f]{8}(?:\s+[0-9a-f]{8})*)\s*$', line)
    if not m: continue
    if re.search(r's_movk_i32 s\d+, 0x8000\b', line): hi.append(idx)
    idx += len(m.group(1).split())
    if 's_endpgm' in line: break
assert idx * 4 == len(code), (idx * 4, len(code))
ws = struct.unpack('<%dI' % (len(code) // 4), code)
for j in hi: assert ws[j] & 0xffff == 0x8000
with open(os.path.join(H, 'overlay_k.h'), 'w', newline='\n') as f:
    f.write('/* gerado por mk_overlay_k.py - nao editar (contador de FPS 0019, overlay.comp) */\n#pragma once\n#include <stdint.h>\n')
    f.write('#define OVK_R1 %#x\n#define OVK_R2 %#x\n' % (r1, r2))
    f.write('static const uint16_t OVK_HI[] = {%s};\n' % ', '.join(map(str, hi)))
    f.write('static const uint32_t OVK_CODE[%d] = {\n' % len(ws) + ''.join('  ' + ', '.join('%#010x' % x for x in ws[k:k + 8]) + ',\n' for k in range(0, len(ws), 8)) + '};\n')
print(len(code), 'bytes', hex(r1), hex(r2), 'hi', hi)
