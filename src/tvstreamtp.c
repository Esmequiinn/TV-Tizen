#include "tvstreamtp.h"
#include "rede.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

static pthread_mutex_t cacheMx = PTHREAD_MUTEX_INITIALIZER;

#define STP_UA "Mozilla/5.0 (Linux; Android 10) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Mobile Safari/537.36"

static const struct { const char *norm, *ids; } MAPA[] = {
  { "canal5", "stp:canal5mx" },
  { "azteca7", "stp:azteca7" },
  { "telefe", "stp:telefe" },
  { "espn", "stp:espnmx" },
  { "espn2", "stp:espn2mx" },
  { "espn3", "stp:espn3mx" },
  { "espn4", "stp:espn4" },
  { "espn5", "stp:espn5" },
  { "espn6", "stp:espn6" },
  { "espn7", "stp:espn7" },
  { "espnpremium", "stp:espnpremium" },
  { "tudn", "stp:tudnmx" },
  { "foxsports", "stp:foxsportsmx" },
  { "foxsports2", "stp:foxsports2mx" },
  { "foxsports3", "stp:foxsports3mx" },
  { "winsports", "stp:winsports" },
  { "dsports", "stp:dsports;stp:dsports2;stp:dsportsplus" },
  { "tntsports", "stp:tntsports" },
  { "unicable", "tgh:unicable" },
  { "aztecauno", "tgh:aztecauno" },
  { "disneychannel", "tgh:disneychannel" },
  { "cartoonnetwork", "tgh:cartoonnetwork" },
  { "tooncast", "tgh:tooncast" },
  { "discoverychannel", "tgh:discoverychannel" },
  { "history", "tgh:history" },
  { "history2", "tgh:history2" },
  { "natgeo", "tgh:natgeo" },
  { "nationalgeographic", "tgh:natgeo" },
  { "universalchannel", "tgh:universalchannel" },
  { "universal", "tgh:universalchannel" },
  { "tnt", "tgh:tnt" },
  { "tntseries", "tgh:tntseries" },
  { "starchannel", "tgh:starchannel" },
  { "cinemax", "tgh:cinemax" },
  { "space", "tgh:space" },
  { "warnerchannel", "tgh:warnerchannel" },
  { "warner", "tgh:warnerchannel" },
  { "cinecanal", "tgh:cinecanal" },
  { "fx", "tgh:fx" },
  { "axn", "tgh:axn" },
  { "amc", "tgh:amc" },
  { "studiouniversal", "tgh:studiouniversal" },
  { "golden", "tgh:golden" },
  { "goldenedge", "tgh:goldenedge" },
  { "canalsony", "tgh:canalsony" },
  { "sony", "tgh:canalsony" },
  { "distritocomedia", "tgh:distritocomedia" },
};

typedef struct { char tok[48], url[1024], ref[256]; time_t quando; } Cache;
static Cache cache[64];

int tvstreamtp_ids(const char *norm, const char *ids[], int max) {
  static char buf[8][56];
  static const char *srv[] = { "live", "live2", "live3" };
  size_t i;
  int n = 0;
  const char *p;
  if (!norm || !*norm) return 0;
  for (i = 0; i < sizeof MAPA / sizeof MAPA[0]; i++) {
    char base[48];
    if (strcmp(MAPA[i].norm, norm)) continue;
    p = MAPA[i].ids;
    while (*p && n < max && n < 8) {
      size_t k = 0;
      while (*p && *p != ';' && k + 1 < sizeof base) base[k++] = *p++;
      base[k] = 0;
      if (!strncmp(base, "tgh:", 4)) {
        int t;
        for (t = 0; t < 3 && n < max && n < 8; t++) {
          snprintf(buf[n], sizeof buf[n], "%s@%s", base, srv[t]);
          ids[n] = buf[n];
          n++;
        }
      } else {
        snprintf(buf[n], sizeof buf[n], "%s", base);
        ids[n] = buf[n];
        n++;
      }
      if (*p == ';') p++;
    }
    return n;
  }
  return 0;
}

int tvstreamtp_es(const char *url) {
  return url && (!strncmp(url, "stp:", 4) || !strncmp(url, "tgh:", 4));
}

const char *tvstreamtp_etiqueta(const char *token) {
  if (token && !strncmp(token, "tgh:", 4)) return "tvgratishd";
  return "streamtp";
}

const char *tvstreamtp_cab(const char *token) {
  static char cab[700];
  if (token && !strncmp(token, "tgh:", 4)) {
    int i;
    const char *ref = NULL;
    char origem[160];
    static char refcopia[256];
    refcopia[0] = 0;
    pthread_mutex_lock(&cacheMx);
    for (i = 0; i < 64; i++) if (!strcmp(cache[i].tok, token) && cache[i].ref[0]) { snprintf(refcopia, sizeof refcopia, "%s", cache[i].ref); break; }
    pthread_mutex_unlock(&cacheMx);
    ref = refcopia[0] ? refcopia : "https://regionales.saohgdassregions.com/";
    origem[0] = 0;
    { const char *p = strstr(ref, "://");
      if (p) { const char *b = p + 3, *e = b; while (*e && *e != '/') e++;
        snprintf(origem, sizeof origem, "%.*s%.*s", (int)(p + 3 - ref), ref, (int)(e - b), b); } }
    snprintf(cab, sizeof cab,
      "User-Agent: " STP_UA "\nReferer: %s\nOrigin: %s\n", ref, origem[0] ? origem : "https://regionales.saohgdassregions.com");
    return cab;
  }
  return "User-Agent: " STP_UA "\nReferer: https://streamtp99a.sbs/\nOrigin: https://streamtp99a.sbs\n";
}


static void desescapar(char *s) {
  char *d = s;
  for (; *s; s++) {
    if (s[0] == '\\' && s[1] == '/') { *d++ = '/'; s++; }
    else *d++ = *s;
  }
  *d = 0;
}

static char *extrairUrl(char *html, const char *needle) {
  static char out[512];
  char *h = strstr(html, needle), *ini, *fim, *d, *s;
  size_t n;
  if (!h) return NULL;
  ini = h;
  while (ini > html) {
    char c = ini[-1];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        c == ':' || c == '/' || c == '.' || c == '?' || c == '=' || c == '&' ||
        c == '-' || c == '_' || c == '%' || c == ';') ini--;
    else break;
  }
  fim = h;
  while (*fim) {
    char c = *fim;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        c == ':' || c == '/' || c == '.' || c == '?' || c == '=' || c == '&' ||
        c == '-' || c == '_' || c == '%' || c == ';') fim++;
    else break;
  }
  n = (size_t)(fim - ini);
  if (n == 0 || n >= sizeof out) return NULL;
  for (s = ini, d = out; s < fim;) {
    if (!strncmp(s, "&amp;", 5)) { *d++ = '&'; s += 5; }
    else *d++ = *s++;
  }
  *d = 0;
  if (strncmp(out, "http", 4)) return NULL;
  return out;
}

static char *extrairM3u8(char *html) {
  static const char *marca[] = { "domhsd", "regionales", "mono.m3u8", "index.m3u8", ".m3u8" };
  int m;
  for (m = 0; m < 5; m++) {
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

void tvstreamtp_invalidar(const char *token) {
  int i;
  if (!token) return;
  pthread_mutex_lock(&cacheMx);
  for (i = 0; i < 64; i++) if (!strcmp(cache[i].tok, token)) { cache[i].tok[0] = 0; break; }
  pthread_mutex_unlock(&cacheMx);
}

const char *tvstreamtp_cacheado(const char *token) {
  static char u[1024];
  int i;
  time_t agora = time(NULL);
  u[0] = 0;
  pthread_mutex_lock(&cacheMx);
  for (i = 0; i < 64; i++)
    if (!strcmp(cache[i].tok, token) && agora - cache[i].quando < 4 * 3600) { snprintf(u, sizeof u, "%s", cache[i].url); break; }
  pthread_mutex_unlock(&cacheMx);
  return u[0] ? u : NULL;
}

static pthread_t stpWkr;
static volatile int stpWkrRun, stpWkrDone, stpWkrOk;
static char stpWkrTok[48];

static void *stpWorker(void *a) {
  const char *r;
  (void)a;
  r = tvstreamtp_resolver(stpWkrTok);
  stpWkrOk = r ? 1 : 0;
  stpWkrDone = 1;
  stpWkrRun = 0;
  return NULL;
}

int tvstreamtp_async(const char *token) {
  if (!tvstreamtp_es(token)) return -1;
  if (tvstreamtp_cacheado(token)) return 1;
  if (stpWkrRun) return 0;
  if (stpWkrDone && !strcmp(stpWkrTok, token)) {
    stpWkrDone = 0;
    return stpWkrOk && tvstreamtp_cacheado(token) ? 1 : -1;
  }
  stpWkrDone = 0;
  stpWkrOk = 0;
  snprintf(stpWkrTok, sizeof stpWkrTok, "%s", token);
  stpWkrRun = 1;
  if (pthread_create(&stpWkr, NULL, stpWorker, NULL) != 0) { stpWkrRun = 0; return -1; }
  pthread_detach(stpWkr);
  return 0;
}

static char *resolverStp(const char *id) {
  char url[160], *html, *m, *copia = NULL;
  const char *cab[3];
  snprintf(url, sizeof url, "https://streamtp99a.sbs/global1.php?stream=%s", id);
  cab[0] = "User-Agent: " STP_UA;
  cab[1] = "Referer: https://streamtp99a.sbs/";
  cab[2] = NULL;
  html = rede_baixar_com(url, 10, cab);
  if (!html) { printf("[streamtp] %s: la pagina no abrio\n", id); fflush(stdout); return NULL; }
  desescapar(html);
  m = extrairM3u8(html);
  if (m) { copia = malloc(strlen(m) + 1); if (copia) strcpy(copia, m); }
  free(html);
  if (!copia) { printf("[streamtp] %s: no se encontro el m3u8\n", id); fflush(stdout); }
  return copia;
}

static char *extrairSrcTgh(char *html) {
  static char out[1024];
  char *h = strstr(html, "var src"), *q, *s, *d;
  if (!h) return NULL;
  q = strchr(h, '"');
  if (!q) return NULL;
  for (s = q + 1, d = out; *s && *s != '"' && (size_t)(d - out) < sizeof out - 1;) {
    if (!strncmp(s, "&amp;", 5)) { *d++ = '&'; s += 5; }
    else if (s[0] == '\\' && s[1] == '/') { *d++ = '/'; s += 2; }
    else *d++ = *s++;
  }
  *d = 0;
  if (strncmp(out, "http", 4)) return NULL;
  return out;
}

static char *resolverTghRef(const char *payload, char *refOut, size_t refN) {
  char id[48], srv[12], core[200], paginaRef[200], *html, *u, *streamurl = NULL, *m, *copia = NULL;
  const char *cab[3], *at = strchr(payload, '@');
  size_t idn = at ? (size_t)(at - payload) : strlen(payload);
  if (idn >= sizeof id) idn = sizeof id - 1;
  memcpy(id, payload, idn);
  id[idn] = 0;
  snprintf(srv, sizeof srv, "%s", at && at[1] ? at + 1 : "live");
  snprintf(paginaRef, sizeof paginaRef, "Referer: https://www.televisiongratishd.org/%s-en-vivo.php", id);
  cab[0] = "User-Agent: " STP_UA;
  cab[1] = paginaRef;
  cab[2] = NULL;
  snprintf(core, sizeof core, "https://www.televisiongratishd.org/%s/core.php?canal=%s", srv, id);
  html = rede_baixar_com(core, 8, cab);
  if (!html) { printf("[tvgratishd] %s@%s: core no abrio\n", id, srv); fflush(stdout); return NULL; }
  desescapar(html);
  u = extrairUrl(html, "stream.php?canal=");
  if (u) { streamurl = malloc(strlen(u) + 1); if (streamurl) strcpy(streamurl, u); }
  free(html);
  if (!streamurl) { printf("[tvgratishd] %s@%s: sin stream.php\n", id, srv); fflush(stdout); return NULL; }
  html = rede_baixar_com(streamurl, 8, cab);
  if (html) desescapar(html);
  m = html ? extrairSrcTgh(html) : NULL;
  if (!m && html) m = extrairM3u8(html);
  if (m) { copia = malloc(strlen(m) + 1); if (copia) strcpy(copia, m); }
  free(html);
  if (!copia) { free(streamurl); printf("[tvgratishd] %s@%s: sin fuente\n", id, srv); fflush(stdout); return NULL; }
  snprintf(refOut, refN, "%s", streamurl);
  free(streamurl);
  printf("[tvgratishd] %s@%s -> %.50s\n", id, srv, copia);
  fflush(stdout);
  return copia;
}

const char *tvstreamtp_resolver(const char *token) {
  char *m, ref[256];
  int i, livre = -1;
  time_t agora = time(NULL);
  if (!tvstreamtp_es(token)) return NULL;
  { const char *c = tvstreamtp_cacheado(token);
    if (c) { static char hit[1024]; snprintf(hit, sizeof hit, "%s", c); return hit; } }
  ref[0] = 0;
  m = !strncmp(token, "tgh:", 4) ? resolverTghRef(token + 4, ref, sizeof ref) : resolverStp(token + 4);
  if (!m) return NULL;
  pthread_mutex_lock(&cacheMx);
  for (i = 0; i < 64; i++) {
    if (!cache[i].tok[0]) { if (livre < 0) livre = i; continue; }
    if (!strcmp(cache[i].tok, token)) { livre = i; break; }
  }
  if (livre < 0) livre = (int)(agora % 64);
  snprintf(cache[livre].tok, sizeof cache[livre].tok, "%s", token);
  snprintf(cache[livre].url, sizeof cache[livre].url, "%s", m);
  snprintf(cache[livre].ref, sizeof cache[livre].ref, "%s", ref);
  cache[livre].quando = agora;
  pthread_mutex_unlock(&cacheMx);
  free(m);
  printf("[%s] %s -> %.60s\n", tvstreamtp_etiqueta(token), token + 4, cache[livre].url);
  fflush(stdout);
  return cache[livre].url;
}
