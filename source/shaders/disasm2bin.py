"""Extrai o codigo de maquina (hex das linhas ';') da secao disasm do RADV_DEBUG=shaders.
O disassembler abrevia instrucoes iguais seguidas: "(then repeated N times)" - a instrucao anterior e repetida N vezes
(sem isso o codigo sai com instrucoes a menos e os desvios que passam por ali caem no lugar errado)."""
import sys, re, struct
lines = open(sys.argv[1]).read().split("disasm:", 1)[1].splitlines()
out = bytearray(); last = b""
for l in lines:
    m = re.search(r";\s*([0-9a-f]{8}(?:\s+[0-9a-f]{8})*)\s*$", l)
    if m:
        last = b"".join(struct.pack("<I", int(w, 16)) for w in m.group(1).split()); out += last
    else:
        r = re.search(r"\(then repeated (\d+) times\)", l)
        if r: out += last * int(r.group(1))
    if "s_endpgm" in l: break
open(sys.argv[2], "wb").write(out)
print(len(out), "bytes")
