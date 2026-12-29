/* LPZ Framegen - aviso de versao nova (v1.2.1). Pergunta ao GitHub qual e a ultima release (HTTPS pela biblioteca do proprio
 * PS5, como o exemplo http2_get do SDK) e, se for mais nova que esta, avisa e grava /data/lpz/update.txt (a pagina :7979 mostra).
 * So AVISA: nunca baixa nem roda nada. Roda numa linha separada para nao atrasar o launcher (sem internet, so desiste). */
#pragma once
#include <pthread.h>
int sceNetInit(void);
int sceNetPoolCreate(const char *, int, int);
int sceSslInit(size_t);
int sceHttp2Init(int, int, size_t, int);
int sceHttp2CreateTemplate(int, const char *, int, int);
int sceHttp2CreateRequestWithURL(int, const char *, const char *, uint64_t);
int sceHttp2SendRequest(int, const void *, size_t);
int sceHttp2GetStatusCode(int, int *);
int sceHttp2ReadData(int, void *, size_t);
int sceHttp2DeleteRequest(int);
int sceHttp2DeleteTemplate(int);
#define UPDATE_FILE "/data/lpz/update.txt"
#define UPDATE_URL "https://api.github.com/repos/Lilpez/LPZ-Framegen/releases/latest"

static int ver_parse(const char *s, int v[3]) {   /* "v1.2.1" -> 1 2 1 */
  v[0] = v[1] = v[2] = 0; if (*s == 'v' || *s == 'V') s++;
  return sscanf(s, "%d.%d.%d", &v[0], &v[1], &v[2]) >= 2;
}
static int ver_newer(const char *a, const char *b) {   /* a mais nova que b? */
  int x[3], y[3]; if (!ver_parse(a, x) || !ver_parse(b, y)) return 0;
  for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] > y[i];
  return 0;
}
static void *update_thread(void *arg) {
  (void)arg;
  static char buf[16384]; int len = 0, st = -1, net, ssl, http, tmpl, req;
  sceNetInit();
  if ((net = sceNetPoolCreate("lpz_upd", 32 * 1024, 0)) < 0) return NULL;
  if ((ssl = sceSslInit(256 * 1024)) < 0) return NULL;
  if ((http = sceHttp2Init(net, ssl, 256 * 1024, 1)) < 0) return NULL;
  if ((tmpl = sceHttp2CreateTemplate(http, "LPZ-Framegen", 3, 1)) < 0) return NULL;
  if ((req = sceHttp2CreateRequestWithURL(tmpl, "GET", UPDATE_URL, 0)) < 0) { sceHttp2DeleteTemplate(tmpl); return NULL; }
  if (!sceHttp2SendRequest(req, NULL, 0) && !sceHttp2GetStatusCode(req, &st) && st == 200) {
    int r; while (len < (int)sizeof buf - 1 && (r = sceHttp2ReadData(req, buf + len, sizeof buf - 1 - len)) > 0) len += r;
  }
  buf[len] = 0;
  sceHttp2DeleteRequest(req); sceHttp2DeleteTemplate(tmpl);
  char line[96];
  if (st != 200) { snprintf(line, sizeof line, "version: GitHub could not be asked (status %d)", st); logf2(line); return NULL; }
  char *p = strstr(buf, "\"tag_name\""); char tag[24] = "";
  if (p && (p = strchr(p + 10, '"'))) { p++; int i = 0; while (*p && *p != '"' && i < (int)sizeof tag - 1) { char c = *p++; if ((c >= '0' && c <= '9') || c == '.' || c == 'v' || c == 'V') tag[i++] = c; else break; } tag[i] = 0; }
  if (tag[0] && ver_newer(tag, LPZ_VERSION)) {
    FILE *u = fopen(UPDATE_FILE, "w"); if (u) { fprintf(u, "%s\n", tag); fclose(u); }
    char m[140]; snprintf(m, sizeof m, "LPZ Framegen %s is out (you have %s). Download it on GitHub: Lilpez/LPZ-Framegen", tag, LPZ_VERSION); notify(m);
    snprintf(line, sizeof line, "version: %s is available (this is %s)", tag, LPZ_VERSION); logf2(line);
  } else {
    remove(UPDATE_FILE);
    snprintf(line, sizeof line, "version: %s is up to date (GitHub: %s)", LPZ_VERSION, tag[0] ? tag : "?"); logf2(line);
  }
  return NULL;
}
static void update_check_start(void) {
  pthread_t t; if (!pthread_create(&t, NULL, update_thread, NULL)) pthread_detach(t);
}
