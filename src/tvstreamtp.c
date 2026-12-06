#include "tvstreamtp.h"
#include "rede.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define STP_UA "Mozilla/5.0 (Linux; Android 10) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Mobile Safari/537.36"
#define STP_REF "https://streamtp99a.sbs/"
#define STP_ORG "https://streamtp99a.sbs"

static const struct { const char *norm, *ids; } MAPA[] = {
  { "canal5", "canal5mx" },
  { "azteca7", "azteca7" },
  { "telefe", "telefe" },
  { "espn", "espnmx" },
  { "espn2", "espn2mx" },
  { "espn3", "espn3mx" },
  { "espn4", "espn4" },
  { "espn5", "espn5" },
  { "espn6", "espn6" },
  { "espn7", "espn7" },
  { "espnpremium", "espnpremium" },
  { "tudn", "tudnmx" },
  { "foxsports", "foxsportsmx" },
  { "foxsports2", "foxsports2mx" },
  { "foxsports3", "foxsports3mx" },
  { "winsports", "winsports" },
  { "dsports", "dsports;dsports2;dsportsplus" },
  { "tntsports", "tntsports" },
};

int tvstreamtp_ids(const char *norm, const char *ids[], int max) {
  static char buf[8][40];
  size_t i;
  int n = 0;
  const char *p;
  if (!norm || !*norm) return 0;
  for (i = 0; i < sizeof MAPA / sizeof MAPA[0]; i++) {
    if (strcmp(MAPA[i].norm, norm)) continue;
    p = MAPA[i].ids;
    while (*p && n < max && n < 8) {
      size_t k = 0;
      while (*p && *p != ';' && k + 1 < sizeof buf[0]) buf[n][k++] = *p++;
      buf[n][k] = 0;
      ids[n] = buf[n];
      n++;
      if (*p == ';') p++;
    }
    return n;
  }
  return 0;
}

const char *tvstreamtp_cab(void) {
  return "User-Agent: " STP_UA "\nReferer: " STP_REF "\nOrigin: " STP_ORG "\n";
}

typedef struct { char id[40], url[1024]; time_t quando; } Cache;
static Cache cache[64];

static char *extrairM3u8(char *html) {
  static const char *marca[] = { "domhsd", "mono.m3u8", ".m3u8" };
  int m;
  for (m = 0; m < 3; m++) {
    char *h = strstr(html, marca[m]);
    char *ini, *fim;
    static char out[1024];
    size_t n;
    if (!h) continue;
    ini = h;
    while (ini > html) {
      char c = ini[-1];
      if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
          c == ':' || c == '/' || c == '.' || c == '?' || c == '=' || c == '&' ||
          c == '-' || c == '_' || c == '%') ini--;
      else break;
    }
    fim = h;
    while (*fim) {
      char c = *fim;
      if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
          c == ':' || c == '/' || c == '.' || c == '?' || c == '=' || c == '&' ||
          c == '-' || c == '_' || c == '%') fim++;
      else break;
    }
    if (fim <= ini || !strstr(ini, ".m3u8")) continue;
    { char *http = NULL, *q = ini;
      while (q < fim - 4) { if (!strncmp(q, "http", 4)) { http = q; break; } q++; }
      if (http) ini = http;
    }
    n = (size_t)(fim - ini);
    if (n >= sizeof out) continue;
    if (!strncmp(ini, "http", 4)) { memcpy(out, ini, n); out[n] = 0; }
    else if (!strncmp(ini, "//", 2)) snprintf(out, sizeof out, "https:%.*s", (int)n, ini);
    else snprintf(out, sizeof out, "https://%.*s", (int)n, ini);
    return out;
  }
  return NULL;
}

void tvstreamtp_invalidar(const char *id) {
  int i;
  if (!id) return;
  for (i = 0; i < 64; i++) if (!strcmp(cache[i].id, id)) { cache[i].id[0] = 0; return; }
}

const char *tvstreamtp_resolver(const char *id) {
  char url[160], *html, *m;
  const char *cab[3];
  int i, livre = -1;
  time_t agora = time(NULL);
  if (!id || !*id) return NULL;
  for (i = 0; i < 64; i++) {
    if (!cache[i].id[0]) { if (livre < 0) livre = i; continue; }
    if (!strcmp(cache[i].id, id)) {
      if (agora - cache[i].quando < 4 * 3600) return cache[i].url;
      livre = i;
      break;
    }
  }
  snprintf(url, sizeof url, "https://streamtp99a.sbs/global1.php?stream=%s", id);
  cab[0] = "User-Agent: " STP_UA;
  cab[1] = "Referer: " STP_REF;
  cab[2] = NULL;
  html = rede_baixar_com(url, 10, cab);
  if (!html) { printf("[streamtp] %s: la pagina no abrio\n", id); fflush(stdout); return NULL; }
  m = extrairM3u8(html);
  if (!m) { free(html); printf("[streamtp] %s: no se encontro el m3u8 en la pagina\n", id); fflush(stdout); return NULL; }
  if (livre < 0) livre = (int)(agora % 64);
  snprintf(cache[livre].id, sizeof cache[livre].id, "%s", id);
  snprintf(cache[livre].url, sizeof cache[livre].url, "%s", m);
  cache[livre].quando = agora;
  free(html);
  printf("[streamtp] %s -> %.60s\n", id, cache[livre].url);
  fflush(stdout);
  return cache[livre].url;
}
