"""LPZ Framegen - le os compute shaders do LSFG (modo performance, SPIR-V fp16 nativo) do Lossless.dll
instalado pelo jogador (Steam) e grava spv/<id>.spv com os bindings renumerados em ordem (como o lsfg-vk).
Nada do Lossless Scaling vai para o repositorio: os .spv ficam so no PC do jogador."""
import struct, sys, os
DLL = sys.argv[1]
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'spv')
d = open(DLL, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]; assert d[pe:pe+4] == b'PE\0\0'
nsec, = struct.unpack_from('<H', d, pe + 6); opt_sz, = struct.unpack_from('<H', d, pe + 20)
opt = pe + 24; magic, = struct.unpack_from('<H', d, opt)
dd = opt + (112 if magic == 0x20b else 96)
res_rva, = struct.unpack_from('<I', d, dd + 2 * 8)
secs = [struct.unpack_from('<IIII', d, opt + opt_sz + i * 40 + 8) for i in range(nsec)]   # vsize, va, rawsize, raw
def r2o(rva):
    for vs, va, rs, raw in secs:
        if va <= rva < va + max(vs, rs): return raw + rva - va
    raise ValueError(hex(rva))
base = r2o(res_rva)
def entries(off):
    nn, ni = struct.unpack_from('<HH', d, off + 12)
    for i in range(nn + ni):
        name, data = struct.unpack_from('<II', d, off + 16 + i * 8)
        yield name, data
res = {}
for tname, tdata in entries(base):
    if tname != 10 or not tdata & 0x80000000: continue
    for nname, ndata in entries(base + (tdata & 0x7fffffff)):
        if nname & 0x80000000 or not ndata & 0x80000000: continue
        for lname, ldata in entries(base + (ndata & 0x7fffffff)):
            if ldata & 0x80000000: continue
            rva, size = struct.unpack_from('<II', d, base + ldata)
            res[nname] = d[r2o(rva):r2o(rva) + size]; break
IDS = [255, 256] + [290, 291, 292, 293] + [298, 299, 300, 301, 302] + [280, 282, 283, 284, 285] + [286, 287, 288, 289, 281, 294, 295, 296, 297]
def renumber(w):
    sets = {}; slots = []; o = 5
    while o < len(w):
        ln, op = w[o] >> 16, w[o] & 0xffff
        if op == 54: break
        if op == 71 and ln >= 4:
            if w[o + 2] == 34: sets[w[o + 1]] = w[o + 3]
            elif w[o + 2] == 33: slots.append([0, w[o + 3], o + 3])
        o += ln
    for s in slots: s[0] = sets.get(w[s[2] - 2], 0)
    slots.sort(key=lambda s: (s[0], s[1]))
    for i, s in enumerate(slots): w[s[2]] = i
    return w
os.makedirs(OUT, exist_ok=True)
for i in sorted(set(IDS)):
    b = res[i + 49]; assert struct.unpack_from('<I', b)[0] == 0x07230203, i
    w = list(struct.unpack('<%dI' % (len(b) // 4), b))
    w = renumber(w)
    open(os.path.join(OUT, '%d.spv' % i), 'wb').write(struct.pack('<%dI' % len(w), *w))
    # ponto de entrada
    o = 5; ep = '?'
    while o < len(w):
        ln, op = w[o] >> 16, w[o] & 0xffff
        if op == 15: ep = struct.pack('<%dI' % (ln - 3), *w[o + 3:o + ln]).split(b'\0')[0].decode(); break
        o += ln
    print(i, len(b), ep)
