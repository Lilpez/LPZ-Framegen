/* Menoli auto - maestro residente da frame gen.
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
#include "../shared/lpz_notify.h"
#include "../shared/game_build.h"
#include "../shared/power_state.h"   /* (0070) repouso */
typedef struct { uint32_t app_id; uint64_t u1; uint32_t app_type; char title_id[10]; char u2[0x3c]; } app_info_t;
int sceKernelGetAppInfo(pid_t pid, app_info_t *info);
#include "../shared/rest_trace.h"   /* (0071) rastro do repouso, so em build de teste */
static void notify(const char *msg) {
  lpz_notify(msg);
}
static pid_t find_game(void) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}; size_t sz = 0; pid_t found = -1;
  if (sysctl(mib, 4, NULL, &sz, NULL, 0)) return -1;
  void *buf = malloc(sz); if (!buf || sysctl(mib, 4, buf, &sz, NULL, 0)) return -1;
  for (char *p = buf; p < (char *)buf + sz;) { struct kinfo_proc *ki = (struct kinfo_proc *)p; p += ki->ki_structsize;
    app_info_t ai; memset(&ai, 0, sizeof ai);
    if (!sceKernelGetAppInfo(ki->ki_pid, &ai) && !strcmp(ki->ki_comm, "eboot.bin") && gb_app_ok(&ai, sizeof ai)) { found = ki->ki_pid; break; } }
  free(buf); return found;
}
/* the game is only recognised by its title ID: while waiting, write every other running eboot.bin to the log once, so a game that
 * starts under an ID LPZ does not know (or whose ID cannot be read) no longer goes unnoticed */
static void logf2(const char *msg);
static void log_other_titles(void) {
  static char seen[16][24]; static int n;
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}; size_t sz = 0;
  if (n >= 16 || sysctl(mib, 4, NULL, &sz, NULL, 0)) return;
  sz += 16 * 1024; char *buf = malloc(sz); if (!buf) return;
  if (!sysctl(mib, 4, buf, &sz, NULL, 0)) for (char *p = buf; p < buf + sz && n < 16;) { struct kinfo_proc *ki = (struct kinfo_proc *)p; if (ki->ki_structsize <= 0) break; p += ki->ki_structsize;
    if (strcmp(ki->ki_comm, "eboot.bin")) continue;
    app_info_t ai; memset(&ai, 0, sizeof ai); int rc = sceKernelGetAppInfo(ki->ki_pid, &ai);
    if (!rc && gb_app_ok(&ai, sizeof ai)) continue;
    char t[24]; if (rc) snprintf(t, sizeof t, "rc=%#x", (unsigned)rc); else snprintf(t, sizeof t, "%.4s%.10s", (const char *)&ai.app_type, ai.title_id);   /* "PPSA" + digits, see gb_app_ok */
    int old = 0; for (int i = 0; i < n; i++) old |= !strcmp(seen[i], t); if (old) continue;
    strcpy(seen[n++], t); char l[128]; snprintf(l, sizeof l, "another eboot.bin is open (not LPZ's game): pid=%d title=%s", ki->ki_pid, t); logf2(l);
    if (rc) snprintf(l, sizeof l, "LPZ: a game started, but its title ID can't be read (%s)", t); else snprintf(l, sizeof l, "LPZ: %s started. It is not a game LPZ supports", t);
    if (rc || !strncmp(t, "PPSA", 4)) notify(l); }
  free(buf);
}
static intptr_t sym(pid_t pid, const char *lib, const char *name) {
  uint32_t h = 0; if (kernel_dynlib_handle(pid, lib, &h)) return 0; return kernel_dynlib_dlsym(pid, h, name);
}
#define BASE 0x400000
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
static FILE *g_log;
static void logf2(const char *msg) { if (g_log) { fprintf(g_log, "[launcher] %s\n", msg); fflush(g_log); } }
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
/* (0058) o carregador (9021) as vezes recusa na hora (visto no console: "frame gen disparada rc=-3" e o jogo ficou a 30):
 * tenta de novo por ate `secs` segundos, enquanto `pid` (se > 0) continuar aberto */
static int launch_retry(const unsigned char *p, const unsigned char *end, int secs, pid_t pid) {
  int r = launch(p, end);
  for (int i = 0; r && i < secs * 2 && (pid <= 0 || find_game() == pid); i++) { usleep(500000); r = launch(p, end); }
  return r;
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
/* (0051) o jogo esta suspenso (modo de repouso): stat SSTOP ou P_STOPPED, como o game_state do injetor */
static int game_suspended(pid_t pid) {
  if (pid <= 0) return 0;
  static union { struct kinfo_proc ki; char raw[4096]; } u; size_t sz = sizeof u;
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
  if (sysctl(mib, 4, &u, &sz, NULL, 0)) return 0;
  if (sz < __builtin_offsetof(struct kinfo_proc, ki_stat) + 1) return 0;
  return u.ki.ki_stat == 4 /* SSTOP */ || (u.ki.ki_flag & (0x20000 | 0x40000 | 0x80000)) /* P_STOPPED */;
}
/* estado da rotina do 3o buffer (boot3): 2 = pronto, 3 = jogo em HDR (nada acrescentado; frame gen nao roda em HDR ainda) */
static uint32_t third_buffer_state(pid_t pid) {
  if (game_leaving(pid)) return 0;   /* (0008) */
  uint32_t st = 0; kernel_proc_copyout(pid, BASE + GB_CAVE_STATE, &st, 4); return st;
}
/* o desbloqueador (FPS Unlocker: FPS 30, resolucao, sombras, volumetricos, motion blur, correcoes) ja roda? */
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
#include "../shared/lpz_logs.h"   /* (RC21d) /data/lpz/logs */
#ifdef LPZ_UPDATE_CHECK
#include "update_check.h"
#endif   /* (v1.2.1) aviso de versao nova (so avisa) */
static void web_before(void) {
  g_has_lsfg = access("/data/lpz/lossless.pack", R_OK) == 0; settings_load();   /* (RC21f) the pack first: settings_load may save */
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
    g_has_lsfg = access("/data/lpz/lossless.pack", R_OK) == 0;   /* (0067) sem isso o Lossless + Guard virava MihawkGen a cada versao nova */
    settings_load();                                   /* (ja corrige: resolucao ate 60%, modo sem Guard -> padrao) */
    if (!strncmp(v, "v1.3.4", 6) && g_saida == -1) g_saida = 0;   /* (0068) o Auto era o padrao da v1.3.4: volta ao 4K (mapa e celular
                                                                   * errados no 1080p/1440p nativo, issue #98); quem escolher Auto depois fica */
    g_ib = 0; g_vg_stage = 2; g_hdr_guard = 1; g_set.fluxo = 0;
    g_modo_saved = g_set.modo; g_fluxo_saved = 0; settings_save();
  }
  f = fopen("/data/lpz/version.txt", "w"); if (f) { fprintf(f, "%s\n", LPZ_VERSION); fclose(f); }
  char line[120]; snprintf(line, sizeof line, "updated from %s to %s: %d test files deleted, config revised", v[0] ? v : "old version", LPZ_VERSION, n); logf2(line);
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
  static long last; long now = (long)time(NULL); if (last && now - last < 5) return;
  if (!lpz_power_ok()) return;   /* (0070) PS5 suspendendo/suspenso (tambem com o jogo fechado, issue #96): nada no disco */
  /* (0051) issues #83/#90: com o jogo suspenso (repouso) nada de gravar no disco; o carimbo volta quando o jogo rodar.
   * (Um 2o launcher so e carregado com o console acordado; o carimbo velho ate la e normal) */
  { pid_t g = find_game(); if (g > 0 && game_suspended(g)) return; }
  last = now;
  FILE *pf = fopen("/data/lpz/auto.pid", "w"); if (pf) { fprintf(pf, "%d %ld %ld\n", getpid(), boot_time(), now); fclose(pf); }
}
/* (0042) o boot3 ja avisou o motivo (outro mod, VI-Patch): o launcher nao repete um aviso generico */
static int boot3_warned(void) { FILE *w = fopen("/data/lpz/boot3_avisou", "r"); if (!w) return 0; fclose(w); remove("/data/lpz/boot3_avisou"); return 1; }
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
    if (!lpz_power_ok()) { if (g_web >= 0) web_close(); sleep(1); continue; }   /* (0070) repouso: porta 7979 fechada */
    if (g_web_want && g_web < 0) web_open();
    if (g_web >= 0) web_poll(1000); else sleep(1); }
}
/* (49) BUILD NOVA SEM REINICIAR: o launcher fica residente com a frame gen embutida e nunca relia o arquivo; instalar com o
 * jogo fechado nao trocava nada ate o PS5 reiniciar (12/12: a 48 instalada, todas as sessoes rodaram a 47). No comeco de cada
 * ciclo (jogo fechado) compara tamanho+data do elf instalado com os do inicio; mudou: le o arquivo, fecha a pagina, solta o
 * auto.pid e manda o elf novo ao carregador (9021); deu certo -> este launcher sai e o novo assume. Falhou -> segue o antigo. */
#define SELF_ELF "/data/pldmgr/payloads/local/lpz-framegen/lpz_framegen.elf"
static struct stat g_self0; static int g_self_ok;
static void self_mark(void) { g_self_ok = stat(SELF_ELF, &g_self0) == 0; }
static int g_self_skip;
static int self_changed(void) { struct stat st; return !g_self_skip && g_self_ok && !stat(SELF_ELF, &st) && (st.st_size != g_self0.st_size || st.st_mtime != g_self0.st_mtime); }
static void self_update(void) {
  struct stat st; if (!g_self_ok || stat(SELF_ELF, &st) || (st.st_size == g_self0.st_size && st.st_mtime == g_self0.st_mtime)) return;
  if (st.st_size < 4096 || st.st_size > 64 * 1024 * 1024) return;
  sleep(2); struct stat s2; if (stat(SELF_ELF, &s2) || s2.st_size != st.st_size) return;   /* ainda sendo copiado */
  unsigned char *b = malloc((size_t)st.st_size); FILE *e = b ? fopen(SELF_ELF, "rb") : NULL;
  size_t n = e ? fread(b, 1, (size_t)st.st_size, e) : 0; if (e) fclose(e);
  if (n != (size_t)st.st_size || memcmp(b, "\x7f" "ELF", 4)) { free(b); logf2("new build on disk: read failed, keeping the current one"); return; }
  char l[160]; snprintf(l, sizeof l, "new build on disk (%ld bytes): relaunching the launcher with it", (long)st.st_size); logf2(l);
  if (g_web >= 0) web_close();
  remove("/data/lpz/auto.pid");
  int r = launch(b, b + n); free(b);
  if (r) { snprintf(l, sizeof l, "new build: the loader refused it rc=%d, keeping the current one", r); logf2(l); g_self0 = st; return; }
  logf2("new build: sent, this launcher exits"); _exit(0);
}
int main(void) {
  mkdir("/data/lpz", 0777);
  /* (0002) antes de abrir o log: o auto.txt e do launcher que ja esta rodando */
  if (another_launcher()) { notify("LPZ is already running. To load another version, restart the PS5"); return 1; }
  /* (0036) um log so: launcher, boot3 e frame gen escrevem em /data/lpz/LPZ_LOG.txt (cada um abre em "a", sem buffer, uma
   * linha por escrita). O da carga anterior vira LPZ_LOG_prev.txt (depois de um kernel panic o crash fica nele). Os arquivos
   * antigos separados saem, para ninguem mandar um log velho. */
  remove("/data/lpz/LPZ_LOG_prev.txt"); rename("/data/lpz/LPZ_LOG.txt", "/data/lpz/LPZ_LOG_prev.txt");
  { static const char *const old[] = {"/data/lpz/auto.txt", "/data/lpz/auto_prev.txt", "/data/lpz/boot3.txt",
                                      "/data/lpz/mihawk.txt", "/data/lpz/mihawk_prev.txt"};
    for (size_t i = 0; i < sizeof old / sizeof *old; i++) remove(old[i]); }
  g_log = fopen("/data/lpz/LPZ_LOG.txt", "a");   /* (0040) "a": o boot3 e a frame gen escrevem no mesmo arquivo; com "w" o launcher gravava por cima deles */
  if (g_log) { uint32_t fw = kernel_get_fw_version(); char id[16] = "-";
    FILE *fi = fopen("/data/lpz/id.txt", "r"); if (fi) { if (fgets(id, sizeof id, fi)) id[strcspn(id, "\r\n")] = 0; fclose(fi); }
    setvbuf(g_log, NULL, _IONBF, 0); int lk = lpz_logs_link();
    fprintf(g_log, "===== LPZ Framegen " LPZ_VERSION " | fw %x.%02x | ID %s | launcher, boot3 and frame gen in this file =====\n",
            (fw >> 24) & 0xff, (fw >> 16) & 0xff, id);
    if (lk != 1) fprintf(g_log, "logs: %s\n", lk == 2 ? "symbolic link" : "no link in /data/lpz/logs"); }
  logf2("lpz framegen auto: resident");
  logf2("step 1: update cleanup");
  upgrade_clean();
  logf2("step 2: looking for another unlocker");
  /* o que a frame gen precisa do jogo FPS Unlocker agora vem no proprio LPZ (boot3). Se ele estiver rodando junto,
   * ele pode destravar o FPS (o padrao dele e fps=60) e brigar com as mesmas correcoes: avisa. */
  if (unlocker_running()) { logf2("warning: FPS Unlocker is running too (not needed)"); notify("LPZ: the FPS Unlocker is not needed - remove it from autoload"); }
  logf2("step 3: opening the page (port 7979)");
  { int wo = web_open(); char l3[64]; snprintf(l3, sizeof l3, "step 3: page rc=%d", wo); logf2(l3); }
  logf2("step 4: looking up the IP");
  { char ip[32] = "", m[160]; for (int i = 0; i < 10 && !web_ip(ip, sizeof ip); i++) { heartbeat(); sleep(1); }   /* (a rede pode demorar no boot) */
    { char l5[80]; snprintf(l5, sizeof l5, "step 5: IP=%s, sending the notification", ip[0] ? ip : "(none)"); logf2(l5); }
    if (ip[0]) snprintf(m, sizeof m, "LPZ " LPZ_VERSION " ready - open the game (settings: http://%s:%d)", ip, WEB_PORT); else snprintf(m, sizeof m, "LPZ " LPZ_VERSION " ready - open the game");   /* (0042) */
    notify(m); }
#ifdef LPZ_UPDATE_CHECK
  logf2("step 6: version check");
  update_check_start();
#endif
  lpz_power_open(NULL); logf2(g_pw_open == 3 ? "rest mode: system flags open (0070)" : "rest mode: the system flags did not open, going on as before (0070)"); lpz_rest_trace_start();   /* (0070) */
  self_mark();
  logf2("step 7: entering the game cycle");
  remove("/data/lpz/boot3_quieto");   /* (0035) a 1a espera avisa ("ready"); as seguintes nao */
  pid_t last_pid = -1;   /* (0058) o jogo do ciclo anterior */
  for (int ciclo = 1; ; ciclo++) {
    char line[200];
    /* (RC21d) passou de 3 MB: corta no proprio arquivo (comeco + ultimo 1 MB); a sessao anterior nunca e empurrada para fora */
    lpz_log_trim();
    /* 1. sem jogo: dispara o boot3 (ele espera o jogo para sempre) */
    if (ciclo == 1) { if (find_game() > 0) { logf2("the game was already open when LPZ was loaded: waiting for it to close"); notify("LPZ: the game is already open. Close it and start it again"); }
      while (find_game() > 0) idle(2); }   /* (se ligou com o jogo aberto, espera ele fechar) */
    else {   /* (0035) o jogo acabou de fechar: o sistema ainda esta desmontando ele. Nada de payload novo nem notificacao
              * nesse meio. (0058) 3 s seguidos sem o jogo bastam (eram 10: quem reabria rapido ficava sem LPZ, o boot3 ja
              * achava o jogo aberto); e se o jogo reabrir nesse meio (outro pid), o boot3 vai na hora pegar a abertura */
      /* (0059) no console: reabrindo em ~2 s o boot3 ainda chegava tarde (heap do jogo ja criado). Agora: o processo velho
       * sumiu da lista -> meio segundo -> boot3 ja esperando (ele vigia a cada 1 ms) */
      /* (0061) crash ao fechar o jogo no console com a 0059 (causa nao provada: o log nao chegou ao disco). Volta a esperar
       * o sistema desmontar o jogo (5 s seguidos sem ele), olhando a cada 0,1 s: se o jogo reabrir nesse meio, o boot3 vai
       * na hora (ai ja nao ha desmontagem em curso) */
      for (int quiet = 0; quiet < 50; ) { pid_t g = find_game(); if (g > 0 && g != last_pid && !game_leaving(g)) break;
        quiet = g > 0 ? 0 : quiet + 1; usleep(100000); }
    }
    g_self_skip = 0; self_update();   /* (49) jogo fechado: build nova instalada? */
    { FILE *q = fopen("/data/lpz/boot3_quieto", "w"); if (q) fclose(q); }   /* (0042) boot3 sempre calado no "pronto": o aviso e o do launcher */
    remove("/data/lpz/boot3_avisou");                                       /* (0042) marca de falha ja avisada: vale so para este ciclo */
    remove("/data/lpz/boot3_viu");
    int r = launch_retry(elf_boot3, elf_boot3_end, 10, -1);   /* (0058) */
    { static int told; if (r && !told) { told = 1; char m[128]; snprintf(m, sizeof m, "LPZ: can't reach the payload loader on port 9021 (%d). Is elfldr running?", r); notify(m); } }
    snprintf(line, sizeof line, "cycle %d: boot3 started rc=%d", ciclo, r); logf2(line);
    if (r) { if (find_game() > 0) last_pid = find_game(); idle(10); continue; }
    /* 2. espera o jogo abrir e o 3o buffer ser registrado */
    pid_t pid = -1;
    last_pid = -1;
    /* (correcao 0003) o boot3 desiste depois de 10 min sem o jogo (ele vigia a cada 1 ms); sem ele ninguem prepara o jogo:
     * dispara de novo, logo depois de ele sair (601 s), ate o jogo abrir */
    { time_t t0 = time(NULL);
      for (;;) { pid = find_game(); if (pid > 0) break; if (lpz_power_ok()) log_other_titles(); idle(1);
        if (self_changed()) {   /* (49) build nova instalada com o boot3 ja esperando: pede para ele sair (ate 3 s) e relanca */
          { struct stat s1, s2; if (stat(SELF_ELF, &s1)) continue; sleep(3);   /* (51e) ainda sendo copiada pelo FTP: espera ficar parada antes de mandar o boot3 sair */
            if (stat(SELF_ELF, &s2) || s1.st_size != s2.st_size || s1.st_mtime != s2.st_mtime) continue; }
          FILE *q = fopen("/data/lpz/boot3_parar", "w"); if (q) fclose(q);
          for (int w = 0; w < 100 && !access("/data/lpz/boot3_parar", F_OK); w++) usleep(100000);   /* (51) ate 10 s */
          if (access("/data/lpz/boot3_parar", F_OK) || find_game() <= 0) { if (!access("/data/lpz/boot3_parar", F_OK)) { remove("/data/lpz/boot3_parar"); logf2("new build: the old boot3 did not answer (no key), relaunching anyway"); } self_update(); g_self_skip = 1; }
        }
        if (!lpz_power_ok()) { t0 = time(NULL); continue; }   /* (0070) nao dispara o boot3 no repouso; conta de novo ao acordar */
        if (time(NULL) - t0 >= 601) { FILE *q = fopen("/data/lpz/boot3_quieto", "w"); if (q) fclose(q);   /* (0035) sem notificacao */
          r = launch(elf_boot3, elf_boot3_end); t0 = time(NULL);
          snprintf(line, sizeof line, "cycle %d: 10 min without the game, boot3 started again rc=%d", ciclo, r); logf2(line); } } }
    int ok = 0;
    /* rede de seguranca: o boot3 congela o jogo (SIGSTOP) para aplicar as correcoes; se ele cair no meio, o jogo
     * ficaria parado para sempre. Nos primeiros 30 s, manda SIGCONT a cada segundo (sem efeito se ja esta rodando). */
    int hdr = 0, waited = 0;
    snprintf(line, sizeof line, "cycle %d: game found pid=%d", ciclo, pid); logf2(line);
    notify("LPZ: game start seen, preparing 60 FPS");   /* every step shows on screen */
    for (int t = 0; t < 600 && find_game() == pid && !game_leaving(pid); t++, waited = t) {   /* (0008) */
      if (t >= 3 && t < 30) kill(pid, SIGCONT);
      if (t == 8 && access("/data/lpz/boot3_viu", F_OK)) { logf2("boot3 did not answer: it is not running or has crashed");
        notify("LPZ: the preparation part (boot3) isn't running. Please send http://<PS5 IP>:7979/log"); }
      if (t == 90) { uint32_t g[10] = {0}; kernel_proc_copyout(pid, BASE + GB_CAVE_STATE, g, sizeof g); char m[160];
        snprintf(line, sizeof line, "cycle %d: 90 s without the 3rd buffer: state=%u rc_alloc=%d rc_map=%d count=%u", ciclo, g[0], (int)g[6], (int)g[7], g[8]); logf2(line);
        snprintf(m, sizeof m, "LPZ: still no 60 FPS after 90 s (state %u). Please send http://<PS5 IP>:7979/log", g[0]); if (access("/data/lpz/boot3_avisou", F_OK)) notify(m); }
      uint32_t st = third_buffer_state(pid);
      if (st == 2) { ok = 1; break; }
      if (st == 3) { hdr = 1; break; }
      idle(1);
    }
    { uint8_t fm = 0; if (find_game() == pid) kernel_proc_copyout(pid, BASE + GB_DISP_FMT, &fm, 1);   /* (0042) o formato real da tela */
      snprintf(line, sizeof line, "cycle %d: game pid=%d 3rd buffer=%d screen=%s", ciclo, pid, ok, fm == 24 ? "HDR" : fm == 28 ? "SDR" : "?"); logf2(line); }
    if (ok) { uint32_t ax[2] = {0}; kernel_proc_copyout(pid, BASE + GB_CAVE_STATE + 0x28, ax, sizeof ax);   /* (0037) */
      snprintf(line, sizeof line, "cycle %d: the game's 2nd video output=%s, its entry %s", ciclo, ax[1] ? "ON" : "off",
               ax[0] == 2 ? "given back" : ax[0] == 1 ? "NOT given back" : "(old routine)"); logf2(line); }
    if (!ok) {   /* (0036) o motivo por extenso, com o registro da rotina do 3o buffer */
      uint32_t g[10] = {0}; if (find_game() == pid) kernel_proc_copyout(pid, BASE + GB_CAVE_STATE, g, sizeof g);
      snprintf(line, sizeof line, "cycle %d: 3rd-buffer record: state=%u index=%u rc_alloc=%d rc_map=%d count=%u options=%u (waited %d s)",
               ciclo, g[0], g[1], (int)g[6], (int)g[7], g[8], g[9], waited); logf2(line);
      { uint32_t ax[2] = {0}; if (find_game() == pid) kernel_proc_copyout(pid, BASE + GB_CAVE_STATE + 0x28, ax, sizeof ax);   /* (0037) */
        snprintf(line, sizeof line, "cycle %d: 2nd video output=%u entry=%u", ciclo, ax[1], ax[0]); logf2(line); }
      const char *why = hdr ? "game in HDR and the routine has no HDR mode (old boot3?)"
                      : find_game() != pid || game_leaving(pid) ? "the game closed before it registered its screen buffers"
                      : g[0] == 0 ? "the 3rd-buffer routine did not run (boot3 missed the game start: see the boot3 lines above)"
                      : g[0] == 1 ? "the routine ran but the buffer was not created (see rc_alloc/rc_map)"
                      : g[0] == 4 ? "the game registered its buffers before the memory functions were found (see boot3)"
                      : g[0] > 3 ? "another tool wrote to LPZ's memory (mod menu or patch)"
                      : "10 min without the 3rd buffer";
      snprintf(line, sizeof line, "cycle %d: frame gen NOT started: %s", ciclo, why); logf2(line);
    }
    if (hdr) {
      if (!boot3_warned()) notify("LPZ: 60 FPS couldn't start. The game runs at 30 FPS - restart the game to try again");
    } else if (ok) {
      idle(8);                                     /* deixa a abertura assentar */
      if (find_game() == pid) {
        g_web_want = 0; web_close();               /* a pagina passa para o injetor (muda na hora) */
        r = launch_retry(elf_mihawk, elf_mihawk_end, 30, pid);   /* (0058) */
        snprintf(line, sizeof line, "cycle %d: frame gen started rc=%d", ciclo, r); logf2(line);
      }
    } else {
      if (find_game() == pid && !game_leaving(pid) && !boot3_warned()) notify("LPZ: 60 FPS couldn't start. The game runs at 30 FPS - restart the game to try again");
    }
    /* 3. espera o jogo fechar */
    while (find_game() == pid) { if (g_web_want) idle(1); else { heartbeat(); usleep(100000); }
      if (lpz_power_ok() && !access("/data/lpz/repouso_parou", F_OK)) { remove("/data/lpz/repouso_parou");   /* (0070) */
        logf2("the PS5 woke up: frame gen had switched itself off before rest mode");
        notify("LPZ: 60 FPS turned off for rest mode. Restart the game to turn it back on"); } }   /* (0059) com a frame gen rodando (pagina com ela) nota o fechamento em 0,1 s (eram ate 2 s) */
    last_pid = pid;
    snprintf(line, sizeof line, "cycle %d: game closed", ciclo); logf2(line);
    g_web_want = 1;   /* (0059) sem a espera de 2 s aqui: o boot3 tem que estar esperando antes de o jogo reabrir */
  }
  return 0;
}
