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
#include <time.h>
#include <sys/time.h>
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
#ifndef LPZ_VERSION
#define LPZ_VERSION "dev"   /* build.sh passes the git version */
#endif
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
/* estado da rotina do 3o buffer (boot3): 2 = pronto, 3 = jogo em HDR (nada acrescentado; frame gen nao roda em HDR ainda) */
static uint32_t third_buffer_state(pid_t pid) {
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
/* one LPZ at a time: a second launcher (loaded again without a full restart; rest mode keeps payloads alive) would run its
 * own boot3 and injector on the same game - they race, one fakes a crash for the other (p13+p14, p16+p17). The running
 * launcher stamps /data/lpz/auto.pid with its pid, the boot time and the time, every few seconds; a fresh stamp from this
 * boot means one is running. (A process-name check did not work on the console.) */
static long boot_time(void) {
  int mib[2] = {CTL_KERN, KERN_BOOTTIME}; struct timeval tv; size_t sz = sizeof tv;
  return sysctl(mib, 2, &tv, &sz, NULL, 0) ? 0 : (long)tv.tv_sec;
}
static void heartbeat(void) {   /* at most every 5 s: a 40-byte file */
  static long last; long now = (long)time(NULL); if (last && now - last < 5) return; last = now;
  FILE *pf = fopen("/data/lpz/auto.pid", "w"); if (pf) { fprintf(pf, "%d %ld %ld\n", getpid(), boot_time(), (long)time(NULL)); fclose(pf); }
}
static int another_launcher(void) {
  FILE *pf = fopen("/data/lpz/auto.pid", "r"); int op = 0; long ob = 0, ot = 0;
  if (pf) { if (fscanf(pf, "%d %ld %ld", &op, &ob, &ot) != 3) op = 0; fclose(pf); }
  long now = (long)time(NULL);
  if (op > 0 && op != getpid() && ob && ob == boot_time() && now - ot >= 0 && now - ot < 15) return 1;
  heartbeat(); return 0;
}
static void nap(unsigned s) { while (s) { heartbeat(); unsigned k = s < 2 ? s : 2; sleep(k); s -= k; } }
int main(void) {
  mkdir("/data/lpz", 0777);
  if (another_launcher()) { notify("LPZ Framegen: already running - restart the console to load a different version"); return 1; }
  g_log = fopen("/data/lpz/auto.txt", "w");
  logf2("lpz framegen auto " LPZ_VERSION ": residente");
  /* o que a frame gen precisa do jogo FPS Unlocker agora vem no proprio LPZ (boot3). Se ele estiver rodando junto,
   * ele pode destravar o FPS (o padrao dele e fps=60) e brigar com as mesmas correcoes: avisa. */
  if (unlocker_running()) { logf2("aviso: FPS Unlocker rodando junto (nao e preciso)"); notify("LPZ Framegen: the FPS Unlocker is not needed - remove it from autoload"); }
  notify("LPZ Framegen " LPZ_VERSION ": automatic frame generation active");
  for (int ciclo = 1; ; ciclo++) {
    char line[160];
    /* 1. sem jogo: dispara o boot3 (ele espera o jogo para sempre) */
    while (find_game() > 0) nap(2);              /* (se ligou com o jogo aberto, espera ele fechar) */
    int r = launch(elf_boot3, elf_boot3_end);
    snprintf(line, sizeof line, "ciclo %d: boot3 disparado rc=%d", ciclo, r); logf2(line);
    if (r) { nap(10); continue; }
    /* 2. espera o jogo abrir e o 3o buffer ser registrado */
    pid_t pid = -1;
    for (;;) { pid = find_game(); if (pid > 0) break; nap(1); }
    int ok = 0;
    /* rede de seguranca: o boot3 congela o jogo (SIGSTOP) para aplicar as correcoes; se ele cair no meio, o jogo
     * ficaria parado para sempre. Nos primeiros 30 s, manda SIGCONT a cada segundo (sem efeito se ja esta rodando). */
    int hdr = 0;
    for (int t = 0; t < 600 && find_game() == pid; t++) {
      if (t >= 3 && t < 30) kill(pid, SIGCONT);
      uint32_t st = third_buffer_state(pid);
      if (st == 2) { ok = 1; break; }
      if (st == 3) { hdr = 1; break; }
      nap(1);
    }
    snprintf(line, sizeof line, "ciclo %d: jogo pid=%d 3o buffer=%d hdr=%d", ciclo, pid, ok, hdr); logf2(line);
    if (hdr) {
      notify("LPZ Framegen: off because HDR is on and HDR mode is Off. Turn HDR off in the PS5 settings, or set hdr_mode=1 in /data/lpz/config.txt");
    } else if (ok) {
      nap(8);                                     /* deixa a abertura assentar */
      if (find_game() == pid) {
        r = launch(elf_mihawk, elf_mihawk_end);
        snprintf(line, sizeof line, "ciclo %d: frame gen disparada rc=%d", ciclo, r); logf2(line);
      }
    } else {
      notify("LPZ Framegen: third buffer missing, frame generation not started");
    }
    /* 3. espera o jogo fechar */
    while (find_game() == pid) nap(2);
    snprintf(line, sizeof line, "ciclo %d: jogo fechou", ciclo); logf2(line);
    nap(2);
  }
  return 0;
}
