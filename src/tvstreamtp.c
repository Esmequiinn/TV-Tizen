#include "tvstreamtp.h"
#include "rede.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

int tvstreamtp_ids(const char *norm, const char *ids[], int max) {
  static char buf[8][48];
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

int tvstreamtp_es(const char *url) {
  return url && (!strncmp(url, "stp:", 4) || !strncmp(url, "tgh:", 4));
}

const char *tvstreamtp_etiqueta(const char *token) {
  if (token && !strncmp(token, "tgh:", 4)) return "tvgratishd";
  return "streamtp";
}

const char *tvstreamtp_cab(const char *token) {
  static char cab[320];
  if (token && !strncmp(token, "tgh:", 4)) {
    snprintf(cab, sizeof cab,
      "User-Agent: " STP_UA "\n"
      "Referer: https://regionales.saohgdassregions.com/stream.php?canal=%s\n"
      "Origin: https://regionales.saohgdassregions.com\n", token + 4);
    return cab;
  }
  return "User-Agent: " STP_UA "\nReferer: https://streamtp99a.sbs/\nOrigin: https://streamtp99a.sbs\n";
}

typedef struct { char tok[48], url[1024]; time_t quando; } Cache;
static Cache cache[64];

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
  for (i = 0; i < 64; i++) if (!strcmp(cache[i].tok, token)) { cache[i].tok[0] = 0; return; }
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
  m = extrairM3u8(html);
  if (m) { copia = malloc(strlen(m) + 1); if (copia) strcpy(copia, m); }
  free(html);
  if (!copia) { printf("[streamtp] %s: no se encontro el m3u8\n", id); fflush(stdout); }
  return copia;
}

static char *resolverTgh(const char *id) {
  char url[200], ref[200], *html, *m, *lista, *copia = NULL;
  const char *cab[3];
  snprintf(url, sizeof url, "https://regionales.saohgdassregions.com/stream.php?canal=%s", id);
  cab[0] = "User-Agent: " STP_UA;
  cab[1] = "Referer: https://www.televisiongratishd.org/";
  cab[2] = NULL;
  html = rede_baixar_com(url, 10, cab);
  if (!html) { printf("[tvgratishd] %s: la pagina no abrio\n", id); fflush(stdout); return NULL; }
  m = extrairM3u8(html);
  if (m) { copia = malloc(strlen(m) + 1); if (copia) strcpy(copia, m); }
  free(html);
  if (!copia) { printf("[tvgratishd] %s: no se encontro el m3u8\n", id); fflush(stdout); return NULL; }
  snprintf(ref, sizeof ref, "Referer: https://regionales.saohgdassregions.com/stream.php?canal=%s", id);
  cab[1] = ref;
  lista = rede_baixar_com(copia, 8, cab);
  if (!lista || !strstr(lista, "#EXTM3U")) {
    free(lista);
    free(copia);
    printf("[tvgratishd] %s: offline (la lista no responde)\n", id);
    fflush(stdout);
    return NULL;
  }
  free(lista);
  return copia;
}

const char *tvstreamtp_resolver(const char *token) {
  char *m;
  int i, livre = -1;
  time_t agora = time(NULL);
  if (!tvstreamtp_es(token)) return NULL;
  for (i = 0; i < 64; i++) {
    if (!cache[i].tok[0]) { if (livre < 0) livre = i; continue; }
    if (!strcmp(cache[i].tok, token)) {
      if (agora - cache[i].quando < 4 * 3600) return cache[i].url;
      livre = i;
      break;
    }
  }
  m = !strncmp(token, "tgh:", 4) ? resolverTgh(token + 4) : resolverStp(token + 4);
  if (!m) return NULL;
  if (livre < 0) livre = (int)(agora % 64);
  snprintf(cache[livre].tok, sizeof cache[livre].tok, "%s", token);
  snprintf(cache[livre].url, sizeof cache[livre].url, "%s", m);
  cache[livre].quando = agora;
  free(m);
  printf("[%s] %s -> %.60s\n", tvstreamtp_etiqueta(token), token + 4, cache[livre].url);
  fflush(stdout);
  return cache[livre].url;
}
