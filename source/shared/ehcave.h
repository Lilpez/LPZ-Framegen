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
#include <unistd.h>
#include <ps5/kernel.h>

#define EH_BASE_VA     0x400000ULL     /* eboot del juego */
#define EH_SPAN        0x1900u         /* 6400 B reservados */
#define EH_CAVE3_OFF   0x0000u         /* rutina del 3er buffer: hasta 0x200 B */
#define EH_CAVE3_MAX   0x0200u
#define EH_BLOB_OFF    0x0200u         /* blob de mihawk: hasta 0x1600 B */
#define EH_BLOB_MAX    0x1700u         /* (0039 LPZ) ate o fim da area: o LPZ nao usa o espaco do wrapper de 120 Hz do Kuri */
#define EH_F120_OFF    0x1800u         /* (Kuri) wrapper de sceVideoOutOpen 120 Hz: NAO usado no LPZ (o blob pode ocupar este espaco) */
#define EH_F120_MAX    0x0080u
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
  if (eh_main_obj(pid, &o)) { if (log) fprintf(log, "eh-cave: modulo principal no encontrado\n"); return 0; }
  uint64_t ehe = o.eh_frame + o.eh_frame_size;
  if (!o.eh_frame || o.eh_frame_size < EH_MIN_SIZE || o.eh_frame < o.mapbase || ehe > o.mapbase + o.mapsize) {
    if (log) fprintf(log, "eh-cave: .eh_frame no valido (%#lx +%#lx, mapa %#lx +%#lx)\n", o.eh_frame, o.eh_frame_size, o.mapbase, o.mapsize);
    return 0;
  }
  uint64_t base = (ehe - EH_TAIL_KEEP - EH_SPAN) & ~0xFULL;
  if (base < o.eh_frame) return 0;
  if (log) fprintf(log, "eh-cave: .eh_frame %#lx +%#lx -> cueva %#llx..%#llx\n", o.eh_frame, o.eh_frame_size,
                   (unsigned long long)base, (unsigned long long)(base + EH_SPAN));
  return base;
}

/* Verify each covering page. Only request a change for a page with known, insufficient permissions. */
static int eh_make_exec(pid_t pid, uint64_t base, FILE *log) {
  const uint64_t page = 0x4000;
  const uint64_t mask = page - 1;
  if (!base || base > (uint64_t)INTPTR_MAX - EH_SPAN - mask) return -1;
  const uint64_t pg = base & ~mask;
  const uint64_t end = (base + EH_SPAN + mask) & ~mask;
  int requested = 0;

  for (uint64_t p = pg; p < end; p += page) {
    int prot = kernel_get_vmem_protection(pid, p, page);
    int rc = 0;
    for (int attempt = 0; attempt < 3 && (prot < 0 || (prot & 7) != 7); attempt++) {
      if (prot >= 0) {
        requested = 1;
        rc = kernel_mprotect(pid, p, page, 7);
      }
      prot = kernel_get_vmem_protection(pid, p, page);
      if ((prot < 0 || (prot & 7) != 7) && attempt < 2) usleep(10000);
      if (prot < 0 || (prot & 7) != 7) prot = kernel_get_vmem_protection(pid, p, page);
    }
    if (prot < 0 || (prot & 7) != 7) {
      if (log) fprintf(log, "eh-cave: page %#lx not RWX after checks (mprotect rc=%d, prot=%#x)\n",
                       (unsigned long)p, rc, (unsigned)prot);
      return -1;
    }
  }
  if (!requested) {
    if (log) fprintf(log, "eh-cave: already RWX (%#lx +%#zx)\n",
                     (unsigned long)pg, (size_t)(end - pg));
    return 0;
  }
  for (uint64_t p = pg; p < end; p += page) {
    int prot = kernel_get_vmem_protection(pid, p, page);
    if (prot < 0 || (prot & 7) != 7) {
      if (log) fprintf(log, "eh-cave: final check page %#lx not RWX (prot=%#x)\n",
                       (unsigned long)p, (unsigned)prot);
      return -1;
    }
  }
  if (log) fprintf(log, "eh-cave: verified RWX (%#lx +%#zx)\n",
                   (unsigned long)pg, (size_t)(end - pg));
  return 0;
}

/* escribe y verifica (sin devolver la proteccion: tiene que seguir ejecutable) */
static int eh_write(pid_t pid, uint64_t addr, const void *buf, size_t len) {
  static uint8_t chk[0x1800];
  if (len > sizeof chk) return -1;
  if (kernel_proc_copyin(pid, buf, (intptr_t)addr, len)) return -2;
  if (kernel_proc_copyout(pid, (intptr_t)addr, chk, len)) return -3;
  return memcmp(chk, buf, len) ? -4 : 0;
}
