"""LPZ boot3 - rotina que substitui a chamada do jogo a sceVideoOutRegisterBuffers2 (0x851e0d5): 3o buffer de tela.
Na 1a vez: se o jogo esta em HDR (byte de formato 24 em 0xE7BBA94, o mesmo que o jogo le logo antes do registro),
NAO acrescenta nada (estado 3) - o jogo fica como sem o LPZ (em HDR a frame gen nao funciona ainda, e o 3o buffer
junto dos buffers de 10 bits travou o console ao fechar o jogo). Em SDR: aloca e mapeia um buffer 4K (32 MiB), poe
na tabela do jogo logo apos os dele e registra count+1. Depois segue para o stub original.
Estado (CAVE_STATE): +0 estado (2 = pronto, 3 = HDR: nada feito), +4 indice do 3o, +8 va, +0x10 phys, +0x18 rc alloc,
+0x1c rc map, +0x20 count original, +0x24 opcoes (bit 0: HDR experimental ligado - acrescenta o 3o buffer tambem em HDR;
o atributo do registro e o do proprio jogo, entao o buffer sai em 2:10:10:10 como os dele).
(0037) +0x28 entrada guardada (1 = guardada, 2 = devolvida), +0x2c flag da 2a saida do jogo (0xE7BBAAC), +0x30 endereco da
entrada, +0x40..0x5f a entrada original. O jogo tem uma tabela de 6 buffers (0xE3BEE20): os da tela principal e, logo depois
(a partir do indice count), os da 2a saida de video (sceVideoOutOpen tipo 1, registrada em 0x851e1c8 logo depois da principal).
O 3o buffer vai em tabela[count], que com a 2a saida ligada ja e o 1o buffer dela: as duas saidas registravam o NOSSO buffer.
Agora a rotina chama o registro ela mesma e devolve a entrada original antes da 2a saida registrar.
(0039) +0x60 tipo da memoria do 3o buffer: 11 em SDR, 12 em HDR (formato 24). O tipo 12 e o que o gk-lzp-lsfg
(github.com/gangouskhan/gk-lzp-lsfg) e o ps5-mvfg usam para buffer de tela HDR extra; o 11 com os buffers de 10 bits
foi o caso que travou o console ao fechar o jogo em HDR.
(0069) o jogo pode registrar os buffers de tela de novo (ex.: abre em HDR e troca para SDR com o HDR do PS5 ligado e o do
jogo desligado): o conjunto novo vinha sem o nosso buffer e o PS5 descartava a troca para o quadro gerado (contador 60, tela
30; 4 de 30 sessoes da v1.3.x, issue #67). Agora todo registro seguinte acrescenta o MESMO buffer (va ja mapeada) e guarda/
devolve a entrada da 2a saida como no 1o. +0x64 quantos registros seguintes, +0x68 o formato do ultimo.
(v1.4.0, XRS) 4o buffer: sem a 2a saida de video, tenta 64 MiB (3o + 4o, o previsto do XRS alterna entre eles); sem
memoria, so o 3o. +0x6c how often the game registered its screen. +0x38 tamanho alocado (0x4000000 = com o 4o), +0x24 bit 1 = o 4o foi registrado (indice do 3o + 1). Monta com o clang (sintaxe Intel); enderecos absolutos (eboot em 0x400000)."""
import os, re, shutil, subprocess, sys, tempfile
B = 0x400000
# (0038) a rotina nao tem mais endereco fixo: vive no fim do .eh_frame do juego (shared/ehcave.h, ideia do Kuri - LPZ),
# fora das cavernas de .text que o VI-Patch usa (0x8F6BC00 era a do "Gyro aim"). Ela so usa enderecos absolutos (movabs)
# e saltos internos, entao roda em qualquer lugar; a chamada do gancho e montada pelo boot3 com o endereco real.
# the addresses come from shared/game_build.h, one table per game version; cave.h carries one routine for each.
HERE = os.path.dirname(os.path.abspath(__file__))
def tables():
    """{1003: {name: value}, 1002: {...}} from game_build.h"""
    out, cur = {}, None
    for line in open(os.path.join(HERE, '../shared/game_build.h'), encoding='utf-8'):
        m = re.match(r'#(?:el)?if LPZ_GAME == (\d+)', line)
        if m: cur = out.setdefault(int(m.group(1)), {})
        elif re.match(r'#(else|endif)', line): cur = None
        m = re.match(r'#define (GB_\w+)\s+(0x[0-9a-fA-F]+)', line)
        if m and cur is not None: cur[m.group(1)] = int(m.group(2), 16)
    return out
def tool(name):
    for n in (os.path.join('C:/Program Files/LLVM/bin', name + '.exe'), name, name + '-18'):
        p = shutil.which(n)
        if p: return p
    sys.exit(name + ' not found')
MMAP = 0x4C505A5F6D6D6170   # placeholder, never called
def routine(t):
    STATE = B + t['GB_CAVE_STATE']     # (v1.2.1) era 0xE7C7F00: outros patches do jogo (VI Patch) guardam dados la; ideia do PR #12/#25
    AUXF = B + t['GB_DISP_AUX']        # (0037) 1 = o jogo abre a 2a saida de video (buffers dela na tabela logo apos os da tela)
    FMT = B + t['GB_DISP_FMT']         # formato dos buffers de tela do jogo: 28 SDR (8 bits), 24 HDR (10 bits)
    REG2, ALLOC, MAP, DMSIZE = (B + t['GB_STUB_' + k] for k in ('REG2', 'ALLOC', 'MAP', 'DMSIZE'))
    # own page for the state of the in-game code (GB_OWN_VA): mmap(OWN, 0x4000, RW, ANON|EXCL|FIXED|PRIVATE, -1, 0); +0x70 = its result.
    # MMAP is a placeholder: boot3 writes the real address, like the memory functions
    own = f"""
movabs rdi, {t['GB_OWN_VA']:#x}
mov esi, 0x4000
mov edx, 3
mov ecx, 0x5012
mov r8, -1
xor r9d, r9d
movabs rax, {MMAP:#x}
call rax
movabs rdx, {STATE:#x}
mov qword ptr [rdx + 0x70], rax
movabs rcx, {t['GB_OWN_VA']:#x}
cmp rax, rcx
jne 4f
mov qword ptr [rcx], 0
4:
mov rax, qword ptr [rdx + 8]
""" if 'GB_OWN_VA' in t else ''
    src = f"""
.intel_syntax noprefix
push rbp
mov rbp, rsp
push rdi
push rsi
push rdx
push rcx
push r8
push r9
sub rsp, 0x20
movabs rax, {STATE:#x}
inc dword ptr [rax + 0x6c]
cmp dword ptr [rax], 2
je again
cmp dword ptr [rax], 0
jne done
mov dword ptr [rax + 0x20], r8d
movabs rcx, {FMT:#x}
movzx ecx, byte ptr [rcx]
cmp ecx, 24
jne sdr
test byte ptr [rax + 0x24], 1
jnz sdr
mov dword ptr [rax], 3
jmp done
sdr:
mov dword ptr [rax], 1
mov qword ptr [rsp + 0x10], 0x2000000
movabs rcx, {AUXF:#x}
cmp byte ptr [rcx], 0
jne 3f
mov qword ptr [rsp + 0x10], 0x4000000
3:
movabs rax, {DMSIZE:#x}
call rax
mov qword ptr [rsp + 0x18], rax
tryalloc:
xor edi, edi
mov rsi, qword ptr [rsp + 0x18]
mov rdx, qword ptr [rsp + 0x10]
mov ecx, 0x200000
movabs r8, {FMT:#x}
movzx r8d, byte ptr [r8]
cmp r8d, 24
mov r8d, 11
jne 2f
mov r8d, 12
2:
movabs r9, {STATE:#x}
mov dword ptr [r9 + 0x60], r8d
lea r9, [rsp]
movabs rax, {ALLOC:#x}
call rax
movabs rdx, {STATE:#x}
mov dword ptr [rdx + 0x18], eax
test eax, eax
jns alloc_ok
cmp qword ptr [rsp + 0x10], 0x4000000
jne done
mov qword ptr [rsp + 0x10], 0x2000000
jmp tryalloc
alloc_ok:
mov rcx, qword ptr [rsp + 0x10]
mov qword ptr [rdx + 0x38], rcx
mov qword ptr [rsp + 8], 0
lea rdi, [rsp + 8]
mov rsi, qword ptr [rsp + 0x10]
mov edx, 0x33
xor ecx, ecx
mov r8, qword ptr [rsp]
mov r9d, 0x200000
movabs rax, {MAP:#x}
call rax
movabs rdx, {STATE:#x}
mov dword ptr [rdx + 0x1c], eax
test eax, eax
js done
mov rax, qword ptr [rsp + 8]
mov qword ptr [rdx + 8], rax
mov rcx, qword ptr [rsp]
mov qword ptr [rdx + 0x10], rcx
{own}addbuf:
mov rcx, qword ptr [rbp - 0x20]
mov r8d, dword ptr [rbp - 0x28]
mov dword ptr [rdx + 4], r8d
shl r8, 5
add rcx, r8
mov qword ptr [rdx + 0x30], rcx
mov r9, qword ptr [rcx]
mov qword ptr [rdx + 0x40], r9
mov r9, qword ptr [rcx + 8]
mov qword ptr [rdx + 0x48], r9
mov r9, qword ptr [rcx + 0x10]
mov qword ptr [rdx + 0x50], r9
mov r9, qword ptr [rcx + 0x18]
mov qword ptr [rdx + 0x58], r9
movabs r9, {AUXF:#x}
movzx r9d, byte ptr [r9]
mov dword ptr [rdx + 0x2c], r9d
mov dword ptr [rdx + 0x28], 1
mov qword ptr [rcx], rax
mov qword ptr [rcx + 8], 0
mov qword ptr [rcx + 0x10], 0
mov qword ptr [rcx + 0x18], 0
inc dword ptr [rbp - 0x28]
cmp qword ptr [rdx + 0x38], 0x4000000
jne one
add rax, 0x2000000
mov qword ptr [rcx + 0x20], rax
mov qword ptr [rcx + 0x28], 0
mov qword ptr [rcx + 0x30], 0
mov qword ptr [rcx + 0x38], 0
inc dword ptr [rbp - 0x28]
or dword ptr [rdx + 0x24], 2
one:
mov dword ptr [rdx], 2
jmp done
again:
mov dword ptr [rax + 0x20], r8d
inc dword ptr [rax + 0x64]
movabs rcx, {FMT:#x}
movzx ecx, byte ptr [rcx]
mov dword ptr [rax + 0x68], ecx
mov rdx, rax
mov rax, qword ptr [rdx + 8]
jmp addbuf
done:
add rsp, 0x20
pop r9
pop r8
pop rcx
pop rdx
pop rsi
pop rdi
pop rbp
sub rsp, 8
push qword ptr [rsp + 24]
push qword ptr [rsp + 24]
movabs rax, {REG2:#x}
call rax
add rsp, 24
movabs rcx, {STATE:#x}
cmp dword ptr [rcx + 0x28], 1
jne 1f
mov rdx, qword ptr [rcx + 0x30]
mov r8, qword ptr [rcx + 0x40]
mov qword ptr [rdx], r8
mov r8, qword ptr [rcx + 0x48]
mov qword ptr [rdx + 8], r8
mov r8, qword ptr [rcx + 0x50]
mov qword ptr [rdx + 0x10], r8
mov r8, qword ptr [rcx + 0x58]
mov qword ptr [rdx + 0x18], r8
mov dword ptr [rcx + 0x28], 2
1:
ret
"""
    with tempfile.TemporaryDirectory() as tmp:
        s, o, b = (os.path.join(tmp, x) for x in ('c.s', 'c.o', 'c.bin'))
        open(s, 'w').write(src)
        subprocess.check_call([tool('clang'), '-target', 'x86_64-unknown-none', '-c', s, '-o', o])
        subprocess.check_call([tool('llvm-objcopy'), '-O', 'binary', '--only-section=.text', o, b])
        code = open(b, 'rb').read()
    # (0037) sem o jmp REG2 no fim: a rotina chama o registro e volta (ret) para devolver a entrada da 2a saida
    assert len(code) <= 0x300, len(code)   # EH_CAVE3_MAX (v1.4.0: 0x300, o 4o buffer do XRS); o blob comeca em +EH_BLOB_OFF
    assert code[-1] == 0xc3, "a rotina termina em ret"
    return code
if __name__ == '__main__':
    T = tables()
    with open(os.path.join(HERE, 'cave.h'), 'w', newline='\n') as f:
        f.write('/* generated by mkcave3.py from ../shared/game_build.h */\n#include "../shared/game_build.h"\n'
                '#define CAVE_MMAP %#xULL\n' % MMAP + '#define CAVE_STATE (0x400000ULL + GB_CAVE_STATE)\n#define CAVE_HOOK (0x400000ULL + GB_REG_HOOK)\n')
        for i, (v, t) in enumerate(sorted(T.items())):
            code = routine(t); print(v, len(code), 'bytes')
            f.write('#%s LPZ_GAME == %d\n' % ('elif' if i else 'if', v))
            f.write('static const uint8_t CAVE_CODE[%d] = {%s};\n' % (len(code), ','.join(str(x) for x in code)))
        f.write('#endif\nstatic const uint8_t CAVE_ORIG[5] = GB_REG_ORIG;\n')
