// SPDX-License-Identifier: GPL-3.0-or-later
// Kuri - LPZ (derivative of LPZ Framegen by Lilpez, GPL-3.0-or-later)
/* [unified] Guarda de coexistencia con VI-Patch. VI-Patch tiene prioridad en todo.
 * Lee /data/vi-patch/vipatch.txt (formato "Nombre =1") y decide sin depender del orden de carga:
 *  - vi_hard_conflict(): una opcion de VI-Patch activada pisa nuestra zona de codigo -> NO inyectar (no tocamos nada).
 *  - vi_on("Nombre"): para ceder un parche propio cuando VI-Patch ya se encarga (clima, vignette, resolucion).
 * Sin archivo (VI-Patch no instalado / primera ejecucion): vi_on() = 0, no se cede nada y no hay conflicto "hard" (todas son opcionales, def=0). */
#pragma once
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "vi_guard_gen.h"
#define VI_CFG_PATH "/data/vi-patch/vipatch.txt"
static int g_vi_state[VI_NGRPS ? 64 : 1], g_vi_loaded, g_vi_present;
static void vi_cfg_load(void) {
  if (g_vi_loaded) return;
  g_vi_loaded = 1;
  for (unsigned i = 0; i < VI_NGRPS; i++) g_vi_state[i] = VI_GRPS[i].def;
  FILE *f = fopen(VI_CFG_PATH, "r"); if (!f) return;
  g_vi_present = 1;
  char l[256];
  while (fgets(l, sizeof l, f)) {
    char *eq = strchr(l, '='); if (!eq) continue;
    *eq = 0; char *k = l; while (*k == ' ' || *k == '\t') k++;
    char *e = k + strlen(k); while (e > k && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
    for (unsigned i = 0; i < VI_NGRPS; i++) if (!strcasecmp(k, VI_GRPS[i].name)) { g_vi_state[i] = atoi(eq + 1) != 0; break; }
  }
  fclose(f);
}
/* 1 = VI-Patch presente y la opcion activada. Sin archivo: 0. */
static int vi_on(const char *name) {
  vi_cfg_load(); if (!g_vi_present) return 0;
  for (unsigned i = 0; i < VI_NGRPS; i++) if (!strcasecmp(name, VI_GRPS[i].name)) return g_vi_state[i];
  return 0;
}
/* nombre de la primera opcion activada que choca con nuestro codigo, o NULL */
static const char *vi_hard_conflict(void) {
  vi_cfg_load(); if (!g_vi_present) return NULL;
  for (unsigned i = 0; i < VI_NGRPS; i++) if (VI_GRPS[i].hard && g_vi_state[i]) return VI_GRPS[i].name;
  return NULL;
}
