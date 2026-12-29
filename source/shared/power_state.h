/* (0070) modo de repouso chegando: as flags de evento do sistema SceSystemStateMgrInfo / SceSystemStateMgrStatus dizem
 * quando o PS5 comeca a suspender. Mecanismo e mascara do PR #95 (melon0918, github.com/Lilpez/LPZ-Framegen/pull/95):
 * "trabalhando" = estado 1000 e nenhum dos bits 0x200000|0x400|0x200|0x100 no status. Testado por ele num Slim FW 12.00.
 * Diferenca nossa: FALHA ABERTO. Se as flags nao abrem ou nao leem (outro firmware), lpz_power_ok() responde 1 (como antes
 * do 0070) e o LPZ segue igual; o log diz uma vez o que abriu. */
#ifndef LPZ_POWER_STATE_H
#define LPZ_POWER_STATE_H
#include <stdint.h>
#include <stdio.h>
typedef intptr_t lpz_ef_t;
int sceKernelOpenEventFlag(lpz_ef_t *ef, const char *name);
int sceKernelPollEventFlag(lpz_ef_t ef, uint64_t bits, unsigned mode, uint64_t *result);
int sceKernelCloseEventFlag(lpz_ef_t ef);

static lpz_ef_t g_pw_ef[2]; static int g_pw_open;   /* 3 = as duas abriram */
static void lpz_power_open(FILE *log) {
  static const char *const names[2] = {"SceSystemStateMgrInfo", "SceSystemStateMgrStatus"};
  int rc[2];
  for (int i = 0; i < 2; i++) { rc[i] = sceKernelOpenEventFlag(&g_pw_ef[i], names[i]); if (!rc[i]) g_pw_open |= 1 << i; }
  if (log) fprintf(log, "rest mode: system flags info=%#x status=%#x (%s)\n", (unsigned)rc[0], (unsigned)rc[1],
                   g_pw_open == 3 ? "LPZ switches itself off before the PS5 suspends" : "did not open: going on as before");
}
/* (0073) aviso falso: as mascaras vieram de dois consoles (FW 12.00 e 13.60). Num console onde esses bits ficam ligados
 * jogando, o LPZ ficava parado para sempre (boot3 sem achar o jogo, frame gen e menu em pausa: "o menu nao abre" no v1.3.5).
 * Duas travas: (1) so vale um "suspendendo" depois de ter visto o sistema normal ao menos uma vez; se as primeiras leituras
 * ja dizem suspendendo, esse firmware fala outra lingua e o sinal e desligado (como antes do 0070).
 * (2) lpz_power_false_alarm(): o injetor chama quando o jogo NAO congelou 3 s depois do aviso; os bits ligados naquele
 * momento passam a ser ignorados (e, se o estado nao e 1000, o sinal todo e desligado). */
#define LPZ_PW_MASK (UINT64_C(0x200000) | UINT64_C(0x80000) | UINT64_C(0x40000) | UINT64_C(0x400) | UINT64_C(0x200) | UINT64_C(0x100))
static uint64_t g_pw_ign, g_pw_last[2]; static int g_pw_seen_ok, g_pw_bad0, g_pw_off;   /* g_pw_off: 1 = desligado por leitura estranha */
static int lpz_power_read(uint64_t v[2]) {
  for (int i = 0; i < 2; i++) {
    v[i] = 0; int rc = sceKernelPollEventFlag(g_pw_ef[i], UINT64_MAX, 2u, &v[i]);
    if (rc && !(i == 1 && (uint32_t)rc == 0x80020010u)) return -1;   /* status sem bit nenhum = EBUSY = 0; outro erro: nao sabe */
    if (rc) v[i] = 0;
  }
  g_pw_last[0] = v[0]; g_pw_last[1] = v[1]; return 0;
}
/* 1 = trabalhando (ou nao sabe), 0 = suspensao comecando/em curso */
static int lpz_power_ok(void) {
  if (g_pw_open != 3) return 1;
  uint64_t v[2];
  if (lpz_power_read(v)) return 1;
  /* (0071) rastro do test4 no FW 13.60: o status liga 0x40000 e depois 0x80000 cerca de 130 ms ANTES de o PS5 congelar o jogo;
   * 0x200000 (a mascara do PR #95) so aparece 20 ms DEPOIS do congelamento, tarde demais. Os dois primeiros entram na mascara */
  if ((uint16_t)v[0] == 1000 && !(v[1] & LPZ_PW_MASK & ~g_pw_ign)) { g_pw_seen_ok = 1; return 1; }
  if (!g_pw_seen_ok) { if (++g_pw_bad0 >= 8) { g_pw_open = 0; g_pw_off = 1; } return 1; }   /* (0073) trava 1 */
  return 0;
}
static uint64_t lpz_power_false_alarm(void) {   /* (0073) trava 2: devolve os bits que passaram a ser ignorados */
  uint64_t v[2]; if (g_pw_open != 3 || lpz_power_read(v)) return 0;
  if ((uint16_t)v[0] != 1000) { g_pw_open = 0; g_pw_off = 1; return 0; }
  uint64_t b = v[1] & LPZ_PW_MASK & ~g_pw_ign; g_pw_ign |= b;
  if (!b) { g_pw_open = 0; g_pw_off = 1; }
  return b;
}
#endif
