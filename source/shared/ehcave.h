// SPDX-License-Identifier: GPL-3.0-or-later
// Kuri - LPZ (derivative of LPZ Framegen by Lilpez, GPL-3.0-or-later)
/* [unified] Cueva de codigo en el FINAL del .eh_frame del juego (RVA calculado en tiempo de ejecucion).
 *
 * Por que: las cuevas de .text (0x8F69300-0x8F6C000, ~11 KB) y el bss (0xE7C6000-0xE7C8000) son de VI-Patch: con todas sus
 * opciones (radio, freecam, gyro, ropa, Mandy...) no queda ningun hueco, y VI-Patch apaga su funcion si encuentra su cueva ocupada.
 * VI-Patch / PS Patch System no usan el .eh_frame del juego, asi que el codigo de LPZ vive ahi y no compite con nada de VI-Patch.
 *
 * Tecnica: la misma que PS Patch System (illusionyy, Apache-2.0; patch/patch_shellcore.c) y VI-Patch usan para SceShellCore:
 * kernel_mprotect(RWX) del modulo + codigo en el final de .eh_frame. El diseno del objeto dynlib sale de PS Patch System (shared/dynlib.h).
 * Coste: se pisan ~6 KB de datos de desenrollado (unwind) al final del .eh_frame; solo importan si el juego lanza/depura una excepcion C++.
 *
 * boot3 (rutina del 3er buffer) y mihawk (blob) calculan la MISMA direccion: no hay que pasarla entre ellos.
 */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <ps5/kernel.h>
#include "game_build.h"

#define EH_BASE_VA     0x400000ULL     /* eboot del juego */
#define EH_SPAN        0x1900u         /* (v1.4.0 LPZ) de volta ao tamanho da v1.3.6: 0x1E00 apagava o desenrolar do runtime C++ e o jogo caia ao abrir (67d3) */
#define EH_CAVE3_OFF   0x0000u         /* rutina del 3er buffer (v1.4.0: + 4o buffer): hasta 0x300 B, mesmo endereco da v1.3.6 */
#define EH_CAVE3_MAX   0x0300u
#define EH_FOV_OFF     0x0300u         /* (v1.4.0 LPZ) campo de vision abierto del XRS (boot3/mkfov.py, codigo + k y mascara) */
#define EH_FOV_MAX     0x0200u
/* (v1.4.0 LPZ) o blob do mihawk (com o XRS, ~6 KB) nao cabe mais junto: vai para o enchimento zerado no fim do segmento
 * somente-leitura do eboot (RVA 0x9ec8ec0..0x9ecc000, 12,3 KB de zeros no 01.002.001, mesma pagina mapeada). So escreve se
 * estiver zerado ou ja com o nosso blob.
 * 01.003.001: the end of the last code page instead (GB_PAD_*, 11.5 KB of zeros). It is executable already, so no protection changes. */
#define PAD_VA         (EH_BASE_VA + GB_PAD_RVA)
#define PAD_END        (EH_BASE_VA + GB_PAD_END)
#define EH_BLOB_MAX    0x1900u
#define EH_TAIL_KEEP   0x40u           /* se respeta el terminador y el ultimo trozo del .eh_frame */
#define EH_MIN_SIZE    0x10000u

struct eh_obj {   /* dynlib_obj_t de PS5 (PS Patch System shared/dynlib.h) */
  unsigned long next, path, unknown0[2]; unsigned int refcount; unsigned long handle;
  unsigned long mapbase, mapsize, textsize, database, datasize, unknown1, unknown1size, entry, unknown2, vaddrbase;
  unsigned int tlsindex; unsigned long tlsinit, tlsinitsize, tlssize, tlsoffset, tlsalign, pltgot, unknown3[6], init, fini;
  unsigned long eh_frame_hdr, eh_frame_hdr_size, eh_frame, eh_frame_size; int status, flags;
  unsigned long unknown4[5], dynsec, unknown5[6];
};

/* modulo principal (mapbase == 0x400000) de la lista de objetos del proceso: proc + 0x3e8 */
static int eh_main_obj(pid_t pid, struct eh_obj *o) {
  intptr_t kproc = kernel_get_proc(pid); unsigned long k = 0;
  if (!kproc || kernel_copyout(kproc + 0x3e8, &k, 8) < 0) return -1;
  for (int n = 0; k && n < 512; n++) {
    if (kernel_copyout((intptr_t)k, o, sizeof *o) < 0) return -1;
    if (o->mapbase == EH_BASE_VA) return 0;
    k = o->next;
  }
  return -1;
}

/* VA del inicio de la cueva (16 alineado), o 0 si no se puede garantizar. No escribe nada. */
static uint64_t eh_cave_base(pid_t pid, FILE *log) {
  struct eh_obj o; memset(&o, 0, sizeof o);
  if (eh_main_obj(pid, &o)) { if (log) fprintf(log, "eh-cave: main module not found\n"); return 0; }
  uint64_t ehe = o.eh_frame + o.eh_frame_size;
  if (!o.eh_frame || o.eh_frame_size < EH_MIN_SIZE || o.eh_frame < o.mapbase || ehe > o.mapbase + o.mapsize) {
    if (log) fprintf(log, "eh-cave: .eh_frame not valid (%#lx +%#lx, map %#lx +%#lx)\n", o.eh_frame, o.eh_frame_size, o.mapbase, o.mapsize);
    return 0;
  }
  uint64_t base = (ehe - EH_TAIL_KEEP - EH_SPAN) & ~0xFULL;
  if (base < o.eh_frame) return 0;
  if (log) fprintf(log, "eh-cave: .eh_frame %#lx +%#lx -> cave %#llx..%#llx\n", o.eh_frame, o.eh_frame_size,
                   (unsigned long long)base, (unsigned long long)(base + EH_SPAN));
  return base;
}

/* (RC25 LPZ) RWX on the 16 KB pages that cover a range, and proof that every page is executable.
 * In the SDK (crt1.o) kernel_mprotect is kernel_set_vmem_protection: no system call, it finds the map entry of the address by walking the
 * process' map tree in kernel memory (kernel_get_vmem_entry), writes the one protection byte (entry + 0x64) of each entry in the range and
 * follows the list. Nothing is locked, so it returns -1 when a read or write of kernel memory fails, when the process is gone (errno
 * untouched), or when the tree changes under the walk - the game mapping memory at that moment - and the address is not found (EFAULT).
 * kernel_get_vmem_protection walks the same tree and reads the same byte, so a page whose entry says 7 is exactly what rc = 0 would have
 * left: it is accepted whatever rc was. Its answer for a whole range can skip holes; asked for ONE page it is the entry that contains that
 * page. Every page is asked twice and both answers must agree. A page without that proof is never written nor jumped to. */
#ifndef EH_GONE
#error "define EH_GONE(pid): 1 = the process is exiting or gone"
#endif
#ifndef EH_USLEEP
#include <unistd.h>
#define EH_USLEEP usleep
#endif
#include <errno.h>
#define EH_TRIES 12             /* 50 ms apart */
static int eh_pages_exec(pid_t pid, intptr_t pg, size_t n, FILE *log) {   /* pages NOT proven executable */
  int bad = 0;
  for (size_t o = 0; o < n; o += 0x4000) { int a = kernel_get_vmem_protection(pid, pg + (intptr_t)o, 0x4000), b = kernel_get_vmem_protection(pid, pg + (intptr_t)o, 0x4000);
    int ok = a >= 0 && a == b && (a & 7) == 7; bad += !ok; if (log) fprintf(log, " %#lx=%#x%s", (unsigned long)(pg + (intptr_t)o), a, a == b ? "" : "(changed)"); }
  return bad;
}
/* 0 = every page is executable; -1 = not; -2 = the game is exiting (not an error: wait for the next one) */
static int eh_rwx(pid_t pid, uint64_t va, size_t len, const char *who, int tries, FILE *log) {
  intptr_t pg = (intptr_t)(va & ~0x3fffULL); size_t n = (size_t)(((va + len + 0x3fff) & ~0x3fffULL) - (uint64_t)pg);
  for (int t = 1; ; t++) {
    if (EH_GONE(pid)) { if (log) fprintf(log, "%s: the game is closing (try %d): nothing written\n", who, t); return -2; }
    errno = 0; int rc = kernel_mprotect(pid, pg, n, 7), e = errno;
    if (log) fprintf(log, "%s: try %d of %d mprotect(RWX) rc=%d errno=%d pages:", who, t, tries, rc, rc ? e : 0);
    int bad = eh_pages_exec(pid, pg, n, log);
    if (log) fprintf(log, " -> %s\n", bad ? "not confirmed" : rc ? "all executable (accepted by page)" : "ok");
    if (!bad) return 0;
    if (t >= tries) break;
    EH_USLEEP(50000);
  }
  if (EH_GONE(pid)) { if (log) fprintf(log, "%s: the game is closing: nothing written\n", who); return -2; }
  return -1;
}
/* RWX (7) sobre las paginas de 16 KB que cubren la cueva, igual que PS Patch System; confirma que quedo ejecutable. */
static int eh_make_exec(pid_t pid, uint64_t base, int tries, FILE *log) { return eh_rwx(pid, base, EH_SPAN, "eh-cave", tries, log); }

/* escribe y verifica (sin devolver la proteccion: tiene que seguir ejecutable) */
static int eh_write(pid_t pid, uint64_t addr, const void *buf, size_t len) {
  static uint8_t chk[0x2000];
  if (len > sizeof chk) return -1;
  if (kernel_proc_copyin(pid, buf, (intptr_t)addr, len)) return -2;
  if (kernel_proc_copyout(pid, (intptr_t)addr, chk, len)) return -3;
  return memcmp(chk, buf, len) ? -4 : 0;
}

/* (v1.4.0 LPZ) area do blob no enchimento do segmento RO: 0 = livre (zerada ou ja nossa) e executavel */
#if GB_PAD_IS_TEXT   /* code pages: already executable, their protection stays as it is (the caller writes with write_code) */
static int pad_prepare(pid_t pid, uint64_t va, const uint8_t *code, size_t len, FILE *log) {
  static uint8_t cur[EH_BLOB_MAX]; int busy = 0;
  if (len > sizeof cur || va < PAD_VA || va + len > PAD_END) return -1;
  if (kernel_proc_copyout(pid, (intptr_t)va, cur, len)) { if (log) fprintf(log, "code area: read failed at %#llx\n", (unsigned long long)va); return -2; }
  if (memcmp(cur, code, len)) for (size_t i = 0; i < len; i++) busy |= cur[i];
  if (busy) { if (log) fprintf(log, "code area: %#llx..%#llx is in use by another mod\n", (unsigned long long)va, (unsigned long long)(va + len)); return -3; }
  for (intptr_t p = (intptr_t)(va & ~0x3fffULL); p < (intptr_t)(va + len); p += 0x4000) { int a = kernel_get_vmem_protection(pid, p, 0x4000);
    if (log) fprintf(log, "code area: page %#lx protection %#x\n", (unsigned long)p, a);
    if (a < 0 || !(a & 4)) return EH_GONE(pid) ? -5 : -4; }
  return 0;
}
#else
static int pad_prepare(pid_t pid, const uint8_t *blob, size_t len, FILE *log) {
  static uint8_t cur[EH_BLOB_MAX]; int busy = 0;
  if (len > sizeof cur || PAD_VA + len > PAD_END) return -1;
  if (kernel_proc_copyout(pid, (intptr_t)PAD_VA, cur, len)) { if (log) fprintf(log, "pad: read failed\n"); return -2; }
  if (memcmp(cur, blob, len)) for (size_t i = 0; i < len; i++) busy |= cur[i];
  if (busy) { if (log) fprintf(log, "pad: area %#llx is in use by another mod\n",(unsigned long long)PAD_VA); return -3; }
  int r = eh_rwx(pid, PAD_VA, len, "pad", EH_TRIES, log);   /* (RC25) */
  return r == -2 ? -5 : r ? -4 : 0;
}
#endif
