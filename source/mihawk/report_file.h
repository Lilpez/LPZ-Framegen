/* (RC21d) LPZ_report.txt: one text for the player to send. Summary (version, ID, options code, time played, mids on time, how the
 * last sessions ended), the lines before the last crash, the error lines and the end of the two logs. Written at 20 s, every 5 min
 * and when "Report a problem" is pressed; the report sent over the network is exactly this text. */
static int g_rep_t; static uint64_t g_rep_ok, g_rep_bad, g_rep_frames, g_rep_real, g_rep_edge, g_rep_jn, g_rep_jl; static int g_rep_par;   /* seconds of play; mids on time / not shown (UI 409/410) */
static const char *big_preset_name(void); static void code_now(uint8_t *o); static const char *code_str(const uint8_t *c, int cur);
static void rep_sizes(uint32_t *v);   /* output and vector texture sizes (main.c) */
#define rep_closed lpz_log_closed
static char *rep_read(const char *path, long max, size_t *len) {   /* the last max bytes, from the start of a line, ending in 0 */
  *len = 0; FILE *o = fopen(path, "rb"); if (!o) return NULL;
  fseek(o, 0, SEEK_END); long sz = ftell(o), at = sz > max ? sz - max : 0; fseek(o, at, SEEK_SET);
  char *b = malloc((size_t)(sz - at) + 1); size_t n = b ? fread(b, 1, (size_t)(sz - at), o) : 0; fclose(o); if (!b) return NULL;
  for (size_t i = 0; i < n; i++) if (!b[i]) b[i] = ' ';
  b[n] = 0; if (at) { char *e = strchr(b, '\n'); if (e) { n -= (size_t)(e + 1 - b); memmove(b, e + 1, n + 1); } }
  *len = n; return b; }
static const char *rep_back(const char *b, const char *end, int lines) {   /* start of the last lines before end */
  while (end > b) { if (end[-1] == '\n' && lines-- <= 0) break; end--; } return end; }
static size_t report_write(FILE *f, const struct mh_state *st, const char **out) {
  static char body[200000]; const size_t cap = sizeof body - 1; size_t n = 0, ll = 0, pl = 0; uint32_t fw = kernel_get_fw_version(); uint8_t cd[16]; uint32_t sz[4]; rep_sizes(sz);
#define RP(...) do { if (n < cap) { int w_ = snprintf(body + n, cap - n, __VA_ARGS__); if (w_ > 0) n = n + (size_t)w_ < cap ? n + (size_t)w_ : cap; } } while (0)
#define RB(p, l) do { size_t l_ = (l); if (l_ > cap - n) l_ = cap - n; memcpy(body + n, (p), l_); n += l_; } while (0)
  char *now = rep_read(LOG_MAIN, 1L << 20, &ll), *prev = rep_read(LOG_PREV, 60000, &pl); *out = body;
  if (!now) { free(prev); fprintf(f, "report: no log\n"); return 0; }
  code_now(cd); uint64_t tot = g_rep_ok + g_rep_bad;
  RP("summary: " LPZ_VERSION " " LPZ_SHOWN " fw %x.%02x ID %s | %s | code %s\n", (fw >> 24) & 0xff, (fw >> 16) & 0xff, g_player_id, big_preset_name(), code_str(cd, -1));
  RP("play time %d min | frames on time %.1f%% (%lu of %lu) | screen %d Hz | hdr %d | output %ux%u | textures %ux%u\n", g_rep_t / 60, tot ? 100.0 * (double)g_rep_ok / (double)tot : 0.0,
     (unsigned long)g_rep_ok, (unsigned long)tot, g_diag.hz, g_hdr, sz[0], sz[1], sz[2], sz[3]);
  RP("real stutters %lu in %lu game frames (queue <= 2 or frame > 36.5 ms) | flip border %lu (a count, not a stutter)\n", (unsigned long)g_rep_real, (unsigned long)g_rep_frames, (unsigned long)g_rep_edge);   /* (RC22) */
  RP("game paused %d s (not counted next) | game frames late while playing %.1f%% (%lu of %lu)\n", g_rep_par, g_rep_jn ? 100.0 * (double)g_rep_jl / (double)g_rep_jn : 0.0, (unsigned long)g_rep_jl, (unsigned long)g_rep_jn);   /* (RC24) */
  RP("game asked for 30 Hz %u (held %u) | went back to 30 Hz %d | pauses (rest mode) %d | controller hook %d rate %d | another mod interfered %d | generated %lu calls %lu | floor held %u ms | previous load %s\n",
     st->game_rate_calls, st->game_rate_held, st->rate_fix, g_diag.pauses, g_diag.pad_rc, g_diag.rate_rc, g_diag.enforced, st->gen_frames, st->calls, st->fast_n / 2,
     g_diag.prev_end < 0 ? "-" : g_diag.prev_end ? "normal" : "halfway");
  /* the last crash: the game opening before this one in the same log, or the previous load */
  const char *cur = NULL, *fg = NULL, *q = now; while ((q = strstr(q, "----- boot3"))) { cur = q; q++; }
  if (cur) { q = now; while ((q = strstr(q, "----- frame gen")) && q < cur) { fg = q; q++; } }
  if (fg) { char tl[3001]; size_t d = (size_t)(cur - fg); if (d > 3000) d = 3000; memcpy(tl, cur - d, d); tl[d] = 0;
    /* the launcher writes "cycle N: game closed" after any end: only the frame generation's own lines count */
    for (char *c = tl; (c = strstr(c, "cycle ")); c++) { char *e = strchr(c, '\n'); if (!e) break; memset(c, ' ', (size_t)(e - c)); c = e; }
    if (!rep_closed(tl)) { RP("\n===== last lines before the crash (previous game start) =====\n"); const char *a = rep_back(fg, cur, 60); RB(a, (size_t)(cur - a)); } }
  if (g_diag.prev_end == 0 && prev) { RP("\n===== last lines before the crash (previous load) =====\n"); const char *a = rep_back(prev, prev + pl, 60); RB(a, (size_t)(prev + pl - a)); }
  /* error lines: the last 20 of this log */
  { static const char *const K[] = {"failed", "refused", "ERROR", "error ", "not found", "unexpected", "not applied"}; const char *ln[20]; int nk = 0;
    for (const char *p = now; *p;) { const char *e = strchr(p, '\n'); size_t l = e ? (size_t)(e - p) : strlen(p); char t[300]; size_t m = l < 299 ? l : 299; memcpy(t, p, m); t[m] = 0;
      for (unsigned k = 0; k < sizeof K / sizeof *K; k++) if (strstr(t, K[k]) && !strstr(t, "average error")) { ln[nk++ % 20] = p; break; }
      p += l + (e != NULL); }
    RP("\n===== errors and refusals (%d in total, the last 20) =====\n", nk);
    for (int i = nk > 20 ? nk - 20 : 0; i < nk; i++) { const char *p = ln[i % 20], *e = strchr(p, '\n'); RB(p, e ? (size_t)(e - p) + 1 : strlen(p)); } }
  /* this session: the opening and the end; then the previous one */
  { const char *a = ll > 110000 ? rep_back(now, now + ll - 110000, 0) : now;
    if (a > now + 12000) { RP("\n===== current session, start =====\n"); const char *e = rep_back(now, now + 12000, 0); RB(now, (size_t)(e - now)); }
    RP("\n===== current session, end (LPZ_latest.txt) =====\n"); RB(a, (size_t)(now + ll - a)); }
  if (prev && n + 2000 < cap) { size_t l = pl < cap - n - 200 ? pl : cap - n - 200; const char *a = rep_back(prev, prev + pl - l, 0);
    RP("\n===== previous load, end (LPZ_previous.txt) =====\n"); RB(a, (size_t)(prev + pl - a)); }
#undef RP
#undef RB
  free(now); free(prev);
  FILE *o = fopen(LOG_REPORT, "wb"); if (o) { fwrite(body, 1, n, o); fclose(o); }
  return n;
}
