/* Menoli auto - maestro residente da frame gen do jogo.
 * Fica rodando: dispara o boot3 (espera o jogo abrir e aplica heap + 3o buffer na abertura) e,
 * quando o 3o buffer estiver registrado, dispara o MihawkGen (ligado ate o jogo fechar).
 * Um elf so: o boot3 e o MihawkGen vao embutidos aqui (.incbin) e sao enviados da memoria ao carregador local
 * (127.0.0.1:9021). Nada precisa ficar em /data/lpz/bin. */
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <signal.h>
#include <ps5/kernel.h>
typedef struct { uint32_t app_id; uint64_t u1; uint32_t app_type; char title_id[10]; char u2[0x3c]; } app_info_t;
int sceKernelGetAppInfo(pid_t pid, app_info_t *info);
int sceNotificationSend(int userId, bool isLogged, const char *payload);
static void notify(const char *msg) {
  char buf[512];
  snprintf(buf, sizeof buf, "{\"rawData\":{\"viewTemplateType\":\"InteractiveToastTemplateB\",\"channelType\":\"Downloads\",\"useCaseId\":\"IDC\",\"toastOverwriteType\":\"No\",\"isImmediate\":true,\"priority\":100,\"viewData\":{\"message\":{\"body\":\"%s\"}},\"platformViews\":{}},\"createdDateTime\":\"2026-01-01T00:00:00.000Z\",\"expirationDuration\":0,\"queueType\":\"NotificationQueue\",\"viewTemplateType\":\"InteractiveToastTemplateB\",\"localNotificationId\":\"lpzfg\"}", msg);
  sceNotificationSend(0xFE, true, buf);
}
static pid_t find_game(void) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}; size_t sz = 0; pid_t found = -1;
  if (sysctl(mib, 4, NULL, &sz, NULL, 0)) return -1;
  void *buf = malloc(sz); if (!buf || sysctl(mib, 4, buf, &sz, NULL, 0)) return -1;
  for (char *p = buf; p < (char *)buf + sz;) { struct kinfo_proc *ki = (struct kinfo_proc *)p; p += ki->ki_structsize;
    app_info_t ai; memset(&ai, 0, sizeof ai);
    if (!sceKernelGetAppInfo(ki->ki_pid, &ai) && !strcmp(ki->ki_comm, "eboot.bin") && strstr(ai.title_id, "38500")) { found = ki->ki_pid; break; } }
  free(buf); return found;
}
static intptr_t sym(pid_t pid, const char *lib, const char *name) {
  uint32_t h = 0; if (kernel_dynlib_handle(pid, lib, &h)) return 0; return kernel_dynlib_dlsym(pid, h, name);
}
#define BASE 0x400000
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
static FILE *g_log;
static void logf2(const char *msg) { if (g_log) { fprintf(g_log, "%s\n", msg); fflush(g_log); } }
/* os dois payloads embutidos (caminhos passados pelo build: -DBOOT3_ELF / -DMIHAWK_ELF) */
#define STR2(x) #x
#define STR(x) STR2(x)
#define EMBED(name, file) __asm__(".section .rodata\n.balign 16\n.global " #name "\n" #name ":\n.incbin \"" file "\"\n" \
  ".global " #name "_end\n" #name "_end:\n.previous\n"); extern const unsigned char name[], name##_end[];
EMBED(elf_boot3, STR(BOOT3_ELF))
EMBED(elf_mihawk, STR(MIHAWK_ELF))
/* manda um ELF (da memoria) para o carregador local (elfldr) */
static int launch(const unsigned char *p, const unsigned char *end) {
  int s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return -2;
  struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(9021); a.sin_addr.s_addr = htonl(0x7f000001);
  if (connect(s, (struct sockaddr *)&a, sizeof a)) { close(s); return -3; }
  int rc = 0;
  while (p < end) { size_t n = end - p > 65536 ? 65536 : (size_t)(end - p); ssize_t w = write(s, p, n); if (w <= 0) { rc = -4; break; } p += w; }
  close(s); return rc;
}
#include <errno.h>
#ifndef P_WEXIT
#define P_WEXIT 0x02000   /* sys/proc.h: saindo */
#endif
#ifndef SZOMB
#define SZOMB 5           /* sys/proc.h: zumbi */
#endif
static int game_leaving(pid_t pid) {   /* (0007/0008) o jogo esta fechando ou ja fechou: nao tocar nele */
  if (pid <= 0) return 0;
  static union { struct kinfo_proc ki; char raw[4096]; } u; size_t sz = sizeof u;
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
  if (sysctl(mib, 4, &u, &sz, NULL, 0)) return errno == ESRCH;
  if (sz < __builtin_offsetof(struct kinfo_proc, ki_stat) + 1) return 0;
  return (u.ki.ki_flag & P_WEXIT) || u.ki.ki_stat == SZOMB;
}
/* estado da rotina do 3o buffer (boot3): 2 = pronto, 3 = jogo em HDR (nada acrescentado; frame gen nao roda em HDR ainda) */
static uint32_t third_buffer_state(pid_t pid) {
  if (game_leaving(pid)) return 0;   /* (0008) */
  uint32_t st = 0; kernel_proc_copyout(pid, BASE + 0xE7C6F80, &st, 4); return st;
}
/* o desbloqueador (FPS Unlocker (leomars32012-cyber): FPS 30, resolucao, sombras, volumetricos, motion blur, correcoes) ja roda? */
static int unlocker_running(void) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}; size_t sz = 0; int found = 0;
  if (sysctl(mib, 4, NULL, &sz, NULL, 0)) return 0;
  void *buf = malloc(sz); if (!buf || sysctl(mib, 4, buf, &sz, NULL, 0)) { free(buf); return 0; }
  for (char *p = buf; p < (char *)buf + sz;) { struct kinfo_proc *ki = (struct kinfo_proc *)p; p += ki->ki_structsize;
    if (strstr(ki->ki_comm, "gtavi_fps") || strstr(ki->ki_comm, "unlockfps")) { found = 1; break; } }
  free(buf); return found;
}
#include <time.h>
#include <sys/time.h>
#define NO_LSFG
#include "../mihawk/state.h"
#include "../mihawk/menu_logic.h"   /* o mesmo menu do jogo, para a pagina */
#define WEB_IN_GAME 0
#include "../mihawk/web_menu.h"   /* (v1.2.1) http://<IP do PS5>:7979 com o jogo fechado: grava no config */
/* (correcao 0001) a consulta de versao usa libSceHttp2/libSceSsl, e com elas o launcher nao iniciava no FW 11.60
 * (nem a 1a notificacao). Desligada por padrao: so entra compilando com -DLPZ_UPDATE_CHECK (e -lSceHttp2 -lSceSsl). */
#ifdef LPZ_UPDATE_CHECK
#include "update_check.h"
#endif   /* (v1.2.1) aviso de versao nova (so avisa) */
static void web_before(void) {
  settings_load(); g_has_lsfg = access("/data/lpz/lossless.pack", R_OK) == 0;
  FILE *f = fopen("/data/lpz/id.txt", "r"); if (f) { if (fgets(g_player_id, sizeof g_player_id, f)) g_player_id[strcspn(g_player_id, "\r\n")] = 0; fclose(f); }
}
static void web_after(void) {
  if (g_report_req) { g_report_req = 0; snprintf(g_msg, sizeof g_msg, "  Reports are sent while the game runs"); }
  g_modo_saved = g_set.modo; settings_save();
}
/* (v1.2.1) primeira vez de uma versao nova: arquivos antigos de teste/diagnostico em /data/lpz mudam o comportamento
 * (sem vsync, Guard parado em HDR, gravacoes...) e o config de versoes antigas pode ter valores que quebram (65/67%,
 * "MihawkGen sem Guard", etapa de vetores de teste). Apaga os arquivos de teste e regrava o config ja corrigido. */
static void upgrade_clean(void) {
  char v[32] = ""; FILE *f = fopen("/data/lpz/version.txt", "r");
  if (f) { if (fgets(v, sizeof v, f)) v[strcspn(v, "\r\n")] = 0; fclose(f); }
  if (!strcmp(v, LPZ_VERSION)) return;
  static const char *const junk[] = {"/data/lpz/sem_vsync", "/data/lpz/hdr_sem_guard", "/data/lpz/quadro_extra", "/data/lpz/gravar",
    "/data/lpz/capturar", "/data/lpz/diag_texturas", "/data/lpz/ib_em_teste", "/data/lpz/modo_em_teste", "/data/lpz/update.txt"};
  int n = 0; for (size_t i = 0; i < sizeof junk / sizeof junk[0]; i++) if (!remove(junk[i])) n++;
  if (!access("/data/lpz/config.txt", F_OK)) {
    settings_load();                                   /* (ja corrige: resolucao ate 60%, modo sem Guard -> padrao) */
    g_ib = 0; g_vg_stage = 2; g_hdr_guard = 1; g_set.fluxo = 0;
    g_modo_saved = g_set.modo; g_fluxo_saved = 0; settings_save();
  }
  f = fopen("/data/lpz/version.txt", "w"); if (f) { fprintf(f, "%s\n", LPZ_VERSION); fclose(f); }
  char line[120]; snprintf(line, sizeof line, "atualizado de %s para %s: %d arquivos de teste apagados, config revisado", v[0] ? v : "versao antiga", LPZ_VERSION, n); logf2(line);
}
static int g_web_want = 1;   /* a porta fica com o injetor enquanto ele roda */
/* (correcao 0002, ideia do thegl0w) um LPZ por vez: o launcher que esta rodando carimba /data/lpz/auto.pid com o seu pid,
 * o horario do boot do console e a hora, a cada 5 s. Um segundo launcher que acha um carimbo recente (menos de 15 s) do
 * mesmo boot sai sem tocar em nada. (Conferir pelo nome do processo nao funciona no console.) */
static long boot_time(void) {
  int mib[2] = {CTL_KERN, KERN_BOOTTIME}; struct timeval tv; size_t sz = sizeof tv;
  return sysctl(mib, 2, &tv, &sz, NULL, 0) ? 0 : (long)tv.tv_sec;
}
static void heartbeat(void) {   /* no maximo a cada 5 s: um arquivo de ~40 bytes */
  static long last; long now = (long)time(NULL); if (last && now - last < 5) return; last = now;
  FILE *pf = fopen("/data/lpz/auto.pid", "w"); if (pf) { fprintf(pf, "%d %ld %ld\n", getpid(), boot_time(), now); fclose(pf); }
}
static int another_launcher(void) {
  FILE *pf = fopen("/data/lpz/auto.pid", "r"); int op = 0; long ob = 0, ot = 0;
  if (pf) { if (fscanf(pf, "%d %ld %ld", &op, &ob, &ot) != 3) op = 0; fclose(pf); }
  long now = (long)time(NULL);
  if (op > 0 && op != getpid() && ob && ob == boot_time() && now - ot >= 0 && now - ot < 15) return 1;
  heartbeat(); return 0;
}
static void idle(int secs) {   /* espera atendendo a pagina */
  time_t end = time(NULL) + secs;
  for (;;) { time_t now = time(NULL); heartbeat(); if (now >= end) return;
    if (g_web_want && g_web < 0) web_open();
    if (g_web >= 0) web_poll(1000); else sleep(1); }
}
int main(void) {
  mkdir("/data/lpz", 0777);
  /* (0002) antes de abrir o log: o auto.txt e do launcher que ja esta rodando */
  if (another_launcher()) { notify("LPZ Framegen: already running - restart the console to load a different version"); return 1; }
  remove("/data/lpz/auto_prev.txt"); rename("/data/lpz/auto.txt", "/data/lpz/auto_prev.txt");   /* (0010) guarda o anterior */
  g_log = fopen("/data/lpz/auto.txt", "w");
  logf2("lpz framegen auto: residente");
  logf2("passo 1: limpeza de atualizacao");
  upgrade_clean();
  logf2("passo 2: procurando outro unlocker");
  /* o que a frame gen precisa do jogo FPS Unlocker agora vem no proprio LPZ (boot3). Se ele estiver rodando junto,
   * ele pode destravar o FPS (o padrao dele e fps=60) e brigar com as mesmas correcoes: avisa. */
  if (unlocker_running()) { logf2("aviso: FPS Unlocker rodando junto (nao e preciso)"); notify("LPZ Framegen: the FPS Unlocker is not needed - remove it from autoload"); }
  logf2("passo 3: abrindo a pagina (porta 7979)");
  { int wo = web_open(); char l3[64]; snprintf(l3, sizeof l3, "passo 3: pagina rc=%d", wo); logf2(l3); }
  logf2("passo 4: buscando o IP");
  { char ip[32] = "", m[160]; for (int i = 0; i < 10 && !web_ip(ip, sizeof ip); i++) { heartbeat(); sleep(1); }   /* (a rede pode demorar no boot) */
    { char l5[80]; snprintf(l5, sizeof l5, "passo 5: IP=%s, mandando a notificacao", ip[0] ? ip : "(nenhum)"); logf2(l5); }
    if (ip[0]) snprintf(m, sizeof m, "LPZ Framegen: active. Settings: http://%s:%d", ip, WEB_PORT); else snprintf(m, sizeof m, "LPZ Framegen: automatic frame generation active");
    notify(m); }
#ifdef LPZ_UPDATE_CHECK
  logf2("passo 6: consulta de versao");
  update_check_start();
#endif
  logf2("passo 7: entrando no ciclo do jogo");
  for (int ciclo = 1; ; ciclo++) {
    char line[160];
    /* 1. sem jogo: dispara o boot3 (ele espera o jogo para sempre) */
    while (find_game() > 0) idle(2);              /* (se ligou com o jogo aberto, espera ele fechar) */
    int r = launch(elf_boot3, elf_boot3_end);
    snprintf(line, sizeof line, "ciclo %d: boot3 disparado rc=%d", ciclo, r); logf2(line);
    if (r) { idle(10); continue; }
    /* 2. espera o jogo abrir e o 3o buffer ser registrado */
    pid_t pid = -1;
    /* (correcao 0003) o boot3 desiste depois de 10 min sem o jogo (ele vigia a cada 1 ms); sem ele ninguem prepara o jogo:
     * dispara de novo, logo depois de ele sair (601 s), ate o jogo abrir */
    { time_t t0 = time(NULL);
      for (;;) { pid = find_game(); if (pid > 0) break; idle(1);
        if (time(NULL) - t0 >= 601) { r = launch(elf_boot3, elf_boot3_end); t0 = time(NULL);
          snprintf(line, sizeof line, "ciclo %d: 10 min sem o jogo, boot3 disparado de novo rc=%d", ciclo, r); logf2(line); } } }
    int ok = 0;
    /* rede de seguranca: o boot3 congela o jogo (SIGSTOP) para aplicar as correcoes; se ele cair no meio, o jogo
     * ficaria parado para sempre. Nos primeiros 30 s, manda SIGCONT a cada segundo (sem efeito se ja esta rodando). */
    int hdr = 0;
    for (int t = 0; t < 600 && find_game() == pid && !game_leaving(pid); t++) {   /* (0008) */
      if (t >= 3 && t < 30) kill(pid, SIGCONT);
      uint32_t st = third_buffer_state(pid);
      if (st == 2) { ok = 1; break; }
      if (st == 3) { hdr = 1; break; }
      idle(1);
    }
    snprintf(line, sizeof line, "ciclo %d: jogo pid=%d 3o buffer=%d hdr=%d", ciclo, pid, ok, hdr); logf2(line);
    if (hdr) {
      notify("LPZ Framegen: off because HDR is on and HDR mode is Off. Turn HDR off in the PS5 settings, or set hdr_mode=1 in /data/lpz/config.txt");
    } else if (ok) {
      idle(8);                                     /* deixa a abertura assentar */
      if (find_game() == pid) {
        g_web_want = 0; web_close();               /* a pagina passa para o injetor (muda na hora) */
        r = launch(elf_mihawk, elf_mihawk_end);
        snprintf(line, sizeof line, "ciclo %d: frame gen disparada rc=%d", ciclo, r); logf2(line);
      }
    } else {
      notify("LPZ Framegen: third buffer missing, frame generation not started");
    }
    /* 3. espera o jogo fechar */
    while (find_game() == pid) idle(2);
    snprintf(line, sizeof line, "ciclo %d: jogo fechou", ciclo); logf2(line);
    g_web_want = 1;
    idle(2);
  }
  return 0;
}
