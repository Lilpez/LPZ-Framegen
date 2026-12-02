"""LPZ Framegen - le os compute shaders do LSFG (modo performance, SPIR-V fp16 nativo) do Lossless.dll
instalado pelo jogador (Steam) e grava spv/<id>.spv com os bindings renumerados em ordem (como o lsfg-vk).
Nada do Lossless Scaling vai para o repositorio: os .spv ficam so no PC do jogador.

(0016) Nao depende mais do numero do recurso no DLL (antes: id + 49, fixo, e qualquer atualizacao do Lossless Scaling que
mudasse a numeracao dava "KeyError"). Agora le todos os SPIR-V do DLL e procura so os 25 que o PS5 usa pelo conteudo:
tipos das bindings (binds.B) e tamanho do grupo (local size), na mesma ordem relativa, preferindo o bloco fp16. Os ids de saida continuam
os de sempre (255, 256, 280-302), entao o resto do builder nao muda.

(0030) DLL sem SPIR-V (so DirectX) e de Lossless Scaling anterior a 3.2.2: a pagina pede para atualizar na Steam.
"""
import struct, sys, os
DLL = sys.argv[1] if len(sys.argv) > 1 else None
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'spv')
SPV_MAGIC = 0x07230203
IDS = [255, 256] + [290, 291, 292, 293] + [298, 299, 300, 301, 302] + [280, 282, 283, 284, 285] + [286, 287, 288, 289, 281, 294, 295, 296, 297]
# tamanho do grupo de cada shader usado (o resto e 8x8)
LOCAL = {255: (32, 32, 1), 302: (32, 32, 1), 256: (16, 16, 1)}

def resources(d):
    """todos os recursos do PE (qualquer tipo, qualquer idioma), em ordem de (tipo, id)"""
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    if d[pe:pe + 4] != b'PE\0\0': raise ValueError('not a Windows DLL')
    nsec, = struct.unpack_from('<H', d, pe + 6); opt_sz, = struct.unpack_from('<H', d, pe + 20)
    opt = pe + 24; magic, = struct.unpack_from('<H', d, opt)
    dd = opt + (112 if magic == 0x20b else 96)
    res_rva, = struct.unpack_from('<I', d, dd + 2 * 8)
    secs = [struct.unpack_from('<IIII', d, opt + opt_sz + i * 40 + 8) for i in range(nsec)]   # vsize, va, rawsize, raw
    def r2o(rva):
        for vs, va, rs, raw in secs:
            if va <= rva < va + max(vs, rs): return raw + rva - va
        raise ValueError(hex(rva))
    if not res_rva: return []
    base = r2o(res_rva)
    def entries(off):
        nn, ni = struct.unpack_from('<HH', d, off + 12)
        for i in range(nn + ni): yield struct.unpack_from('<II', d, off + 16 + i * 8)
    out = []
    for tname, tdata in entries(base):
        if not tdata & 0x80000000: continue
        for nname, ndata in entries(base + (tdata & 0x7fffffff)):
            if not ndata & 0x80000000: continue
            for lname, ldata in entries(base + (ndata & 0x7fffffff)):
                if ldata & 0x80000000: continue
                rva, size = struct.unpack_from('<II', d, base + ldata)
                o = r2o(rva); out.append(((tname, nname), d[o:o + size])); break
    out.sort(key=lambda x: x[0])
    return out

def info(w):
    """(tipos das bindings na ordem set/binding, local size, usa fp16) de um modulo SPIR-V"""
    dec = {}; ty = {}; var = []; ls = None; caps = set(); o = 5
    while o < len(w):
        ln, op = w[o] >> 16, w[o] & 0xffff
        if ln == 0 or o + ln > len(w): break
        a = w[o + 1:o + ln]
        if op == 17: caps.add(a[0])                                   # OpCapability
        elif op == 71 and len(a) >= 3: dec.setdefault(a[0], {})[a[1]] = a[2]   # OpDecorate
        elif op == 16 and len(a) >= 5 and a[1] == 17: ls = tuple(a[2:5])        # OpExecutionMode LocalSize
        elif op == 25: ty[a[0]] = ('img', a[6])                       # OpTypeImage (Sampled: 1 = textura, 2 = storage)
        elif op == 26: ty[a[0]] = ('smp',)                            # OpTypeSampler
        elif op == 27: ty[a[0]] = ('simg',)                           # OpTypeSampledImage
        elif op == 30: ty[a[0]] = ('st',)                             # OpTypeStruct
        elif op in (28, 29): ty[a[0]] = ('arr', a[1])                 # OpTypeArray / RuntimeArray
        elif op == 32: ty[a[0]] = ('ptr', a[2])                       # OpTypePointer
        elif op == 59: var.append((a[0], a[1], a[2]))                 # OpVariable
        o += ln
    b = []
    for t, v, sc in var:
        if 33 not in dec.get(v, {}): continue
        p = ty.get(ty.get(t, ('', 0))[1] if ty.get(t, ('',))[0] == 'ptr' else -1)
        while p and p[0] == 'arr': p = ty.get(p[1])
        k = -1
        if p:
            if p[0] == 'smp': k = 0
            elif p[0] == 'simg': k = 1
            elif p[0] == 'img': k = 2 if p[1] == 1 else 3
            elif p[0] == 'st': k = 6 if sc == 2 else 7
        b.append(((dec[v].get(34, 0), dec[v][33]), k))
    b.sort()
    return tuple(k for _, k in b), ls, 9 in caps

def dxbc_list(d):
    """os shaders DirectX (DXBC) do DLL, na ordem dos recursos (diagnostico)"""
    return [b for _, b in resources(d) if b[:4] == b'DXBC']

def find(d, B):
    """acha os 25 shaders pelo conteudo. Devolve {id: bytes} ou levanta erro explicando o que o DLL tem"""
    mods = [b for _, b in resources(d) if len(b) >= 20 and struct.unpack_from('<I', b)[0] == SPV_MAGIC]
    if not mods:
        n = d.count(b'DXBC')
        if n: raise RuntimeError('NO_SPIRV: this Lossless.dll only has DirectX shaders (%d DXBC, 0 SPIR-V)' % n)
        raise RuntimeError('NO_SHADERS: no shaders found in this file')
    return find_mods(mods, B)

def find_mods(mods, B):
    """a busca da 0016 sobre uma lista de modulos SPIR-V"""
    sig = [info(list(struct.unpack('<%dI' % (len(b) // 4), b[:len(b) // 4 * 4]))) for b in mods]
    want = {i: (tuple(B[i]), LOCAL.get(i, (8, 8, 1))) for i in IDS}
    def ok(j, i): return 0 <= j < len(sig) and sig[j][:2] == want[i]
    # 1) mesma ordem relativa de sempre (255 e o 2o do bloco; 302 o ultimo): procura o deslocamento em que todos batem,
    #    preferindo o bloco fp16 (o Lossless tem o mesmo bloco em fp16 e em fp32)
    first = min(IDS); best = None
    for s in range(len(sig)):
        if all(ok(s + i - first, i) for i in IDS):
            f16 = sum(sig[s + i - first][2] for i in IDS)
            if best is None or f16 > best[1]: best = (s, f16)
    if best:
        s = best[0]
        return {i: mods[s + i - first] for i in IDS}, 'block at #%d, fp16 %d/%d' % (s, best[1], len(IDS))
    # 2) nao achou o conjunto na ordem de sempre: varios shaders tem as mesmas bindings, entao casar um por um poderia
    #    montar um pacote errado sem aviso. Melhor dizer o que faltou.
    miss = [i for i in IDS if not any(ok(j, i) for j in range(len(sig)))]
    if miss: raise RuntimeError('MISSING: %d of the %d shaders the PS5 needs are not in this DLL (%d SPIR-V shaders found; first missing: %d)' % (len(miss), len(IDS), len(sig), miss[0]))
    raise RuntimeError('CHANGED: the shaders are in this DLL but in a different order than the builder knows (%d SPIR-V shaders found)' % len(sig))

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

def write(got):
    """grava spv/<id>.spv (bindings renumeradas) para cada shader achado"""
    os.makedirs(OUT, exist_ok=True)
    for i in sorted(got):
        b = got[i]
        w = renumber(list(struct.unpack('<%dI' % (len(b) // 4), b)))
        open(os.path.join(OUT, '%d.spv' % i), 'wb').write(struct.pack('<%dI' % len(w), *w))
        o = 5; ep = '?'
        while o < len(w):
            ln, op = w[o] >> 16, w[o] & 0xffff
            if op == 15: ep = struct.pack('<%dI' % (ln - 3), *w[o + 3:o + ln]).split(b'\0')[0].decode(); break
            o += ln
        print(i, len(b), ep)

if __name__ == '__main__':
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import binds
    got, how = find(open(DLL, 'rb').read(), binds.B)
    print('found:', how)
    write(got)
