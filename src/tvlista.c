#include "tvlista.h"
#include "tvstreamtp.h"
#include "tvcfg.h"
#include "dados.h"
#include "rede.h"
#include <SDL2/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#define TVL_MAX_CANAIS 20000
#define TVL_MAX_OPS 60000
#define TVL_LINHA 8192

typedef struct {
  TvLista *L;
  int *opCanal;
  int *hash;
  int capHash;
  int *ghash;
  int capGhash;
  char linha[TVL_LINHA];
  size_t nLinha;
  char ext[TVL_LINHA];
  int temExt;
  char ua[512], ref[512], grp[256];
  FILE *copia;
  long long bytes;
} Montagem;

static TvLista *atual;
static TvLista *pronta;
static SDL_mutex *trava;
static SDL_Thread *fio;
static SDL_atomic_t ocupado, estado, pedidoRede;
static volatile long long bytesLidos;
static char erroTexto[256];

static unsigned hashStr(const char *s) {
  unsigned h = 2166136261u;
  for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
  return h;
}

static int arenaAdd(TvLista *L, const char *s, size_t n) {
  int off;
  if (L->nArena + n + 1 > L->capArena) {
    size_t cap = L->capArena ? L->capArena * 2 : 1 << 20;
    char *na;
    while (cap < L->nArena + n + 1) cap *= 2;
    na = realloc(L->arena, cap);
    if (!na) return 0;
    L->arena = na;
    L->capArena = cap;
  }
  off = (int)L->nArena;
  memcpy(L->arena + off, s, n);
  L->arena[off + n] = 0;
  L->nArena += n + 1;
  return off;
}

static int arenaStr(TvLista *L, const char *s) { return arenaAdd(L, s ? s : "", s ? strlen(s) : 0); }

static void listaLiberar(TvLista *L) {
  if (!L) return;
  free(L->arena);
  free(L->canais);
  free(L->ops);
  free(L->grupos);
  free(L);
}

static const struct { const char *u; char a; } ACENTOS[] = {
  { "á", 'a' }, { "à", 'a' }, { "â", 'a' }, { "ã", 'a' }, { "ä", 'a' }, { "Á", 'a' }, { "À", 'a' }, { "Â", 'a' }, { "Ã", 'a' }, { "Ä", 'a' },
  { "é", 'e' }, { "è", 'e' }, { "ê", 'e' }, { "ë", 'e' }, { "É", 'e' }, { "È", 'e' }, { "Ê", 'e' }, { "Ë", 'e' },
  { "í", 'i' }, { "ì", 'i' }, { "î", 'i' }, { "ï", 'i' }, { "Í", 'i' }, { "Ì", 'i' }, { "Î", 'i' }, { "Ï", 'i' },
  { "ó", 'o' }, { "ò", 'o' }, { "ô", 'o' }, { "õ", 'o' }, { "ö", 'o' }, { "Ó", 'o' }, { "Ò", 'o' }, { "Ô", 'o' }, { "Õ", 'o' }, { "Ö", 'o' },
  { "ú", 'u' }, { "ù", 'u' }, { "û", 'u' }, { "ü", 'u' }, { "Ú", 'u' }, { "Ù", 'u' }, { "Û", 'u' }, { "Ü", 'u' },
  { "ñ", 'n' }, { "Ñ", 'n' }, { "ç", 'c' }, { "Ç", 'c' },
};

void tvlista_normalizar(const char *s, char *dst, size_t n) {
  static const char *const FORA[] = { "hd", "fhd", "sd", "uhd", "4k", "hevc", "h265", "h264", "1080p", "1080",
                                      "720p", "720", "backup", "alt", "tv", "hq", "lq", "fullhd", "50fps", "60fps" };
  char tmp[512], tok[128];
  size_t t = 0, k = 0, o = 0;
  int prof = 0;
  if (!n) return;
  dst[0] = 0;
  if (!s) return;
  while (*s && t + 1 < sizeof tmp) {
    unsigned char c = (unsigned char)*s;
    if (c == '(' || c == '[' || c == '{') { prof++; s++; continue; }
    if (c == ')' || c == ']' || c == '}') { if (prof) prof--; s++; continue; }
    if (prof) { s++; continue; }
    if (c >= 0x80) {
      size_t i, achou = 0;
      for (i = 0; i < sizeof ACENTOS / sizeof ACENTOS[0]; i++) {
        size_t m = strlen(ACENTOS[i].u);
        if (!strncmp(s, ACENTOS[i].u, m)) { tmp[t++] = ACENTOS[i].a; s += m; achou = 1; break; }
      }
      if (!achou) { tmp[t++] = ' '; s++; while ((*s & 0xC0) == 0x80) s++; }
      continue;
    }
    tmp[t++] = isalnum(c) ? (char)tolower(c) : ' ';
    s++;
  }
  tmp[t] = 0;
  for (t = 0;; t++) {
    char c = tmp[t];
    if (c && c != ' ') { if (k + 1 < sizeof tok) tok[k++] = c; continue; }
    if (k) {
      size_t i;
      int fora = 0;
      tok[k] = 0;
      for (i = 0; i < sizeof FORA / sizeof FORA[0]; i++) if (!strcmp(tok, FORA[i])) { fora = 1; break; }
      if (!fora && o + k + 1 < n) { memcpy(dst + o, tok, k); o += k; }
      k = 0;
    }
    if (!c) break;
  }
  dst[o] = 0;
  if (!o) {
    for (t = 0; tmp[t] && o + 1 < n; t++) if (tmp[t] != ' ') dst[o++] = tmp[t];
    dst[o] = 0;
  }
}

static int atributo(const char *linha, const char *nome, char *dst, size_t n) {
  size_t k = strlen(nome);
  const char *p = linha;
  dst[0] = 0;
  while ((p = strstr(p, nome))) {
    if ((p == linha || p[-1] == ' ' || p[-1] == '\t' || p[-1] == ',' || p[-1] == ':') && p[k] == '=') {
      const char *v = p + k + 1, *f;
      char aspa = *v;
      size_t m;
      if (aspa == '"' || aspa == '\'') { v++; f = strchr(v, aspa); }
      else f = v + strcspn(v, " \t,");
      if (!f) f = v + strlen(v);
      m = (size_t)(f - v);
      if (m >= n) m = n - 1;
      memcpy(dst, v, m);
      dst[m] = 0;
      return 1;
    }
    p += k;
  }
  return 0;
}

static void nomeDe(const char *linha, char *dst, size_t n) {
  const char *p = linha, *virg = NULL;
  int aspas = 0;
  size_t m;
  for (; *p; p++) {
    if (*p == '"') aspas = !aspas;
    else if (*p == ',' && !aspas) virg = p;
  }
  dst[0] = 0;
  if (!virg) return;
  virg++;
  while (*virg == ' ' || *virg == '\t') virg++;
  m = strlen(virg);
  while (m && (virg[m - 1] == ' ' || virg[m - 1] == '\t')) m--;
  if (m >= n) m = n - 1;
  memcpy(dst, virg, m);
  dst[m] = 0;
}

static int ehVod(const char *url) {
  char low[1024];
  size_t i, n;
  static const char *const EXT[] = { ".mp4", ".mkv", ".avi", ".mov", ".wmv", ".m4v", ".mp3", ".flac" };
  for (i = 0; url[i] && i + 1 < sizeof low; i++) low[i] = (char)tolower((unsigned char)url[i]);
  low[i] = 0;
  if (strstr(low, "/movie/") || strstr(low, "/series/")) return 1;
  n = strcspn(low, "?#|");
  low[n] = 0;
  for (i = 0; i < sizeof EXT / sizeof EXT[0]; i++) {
    size_t k = strlen(EXT[i]);
    if (n >= k && !strcmp(low + n - k, EXT[i])) return 1;
  }
  return 0;
}

static int hashAchar(Montagem *M, const char *chave) {
  unsigned h = hashStr(chave) & (unsigned)(M->capHash - 1);
  while (M->hash[h] >= 0) {
    if (!strcmp(TV_S(M->L, M->L->canais[M->hash[h]].chave), chave)) return M->hash[h];
    h = (h + 1) & (unsigned)(M->capHash - 1);
  }
  return -1;
}

static void hashPor(Montagem *M, int c) {
  unsigned h = hashStr(TV_S(M->L, M->L->canais[c].chave)) & (unsigned)(M->capHash - 1);
  while (M->hash[h] >= 0) h = (h + 1) & (unsigned)(M->capHash - 1);
  M->hash[h] = c;
}

static int grupoIndice(Montagem *M, const char *g) {
  TvLista *L = M->L;
  unsigned h = hashStr(g) & (unsigned)(M->capGhash - 1);
  while (M->ghash[h] >= 0) {
    if (!strcmp(TV_S(L, L->grupos[M->ghash[h]]), g)) return M->ghash[h];
    h = (h + 1) & (unsigned)(M->capGhash - 1);
  }
  if (L->nGrupos >= M->capGhash / 2) return 0;
  if (L->nGrupos == L->capGrupos) {
    int cap = L->capGrupos ? L->capGrupos * 2 : 64;
    int *ng = realloc(L->grupos, sizeof(int) * (size_t)cap);
    if (!ng) return 0;
    L->grupos = ng;
    L->capGrupos = cap;
  }
  L->grupos[L->nGrupos] = arenaStr(L, g);
  M->ghash[h] = L->nGrupos;
  return L->nGrupos++;
}

static void entrada(Montagem *M, const char *url) {
  TvLista *L = M->L;
  char nome[400], tvgid[256], tvgnome[400], logo[1024], grupo[256], chave[512], norm[256], urlLimpa[4096], cab[1200];
  char ua[512], ref[512];
  int c;
  const char *bar;
  size_t nu;
  if (!M->temExt) return;
  M->temExt = 0;
  if (ehVod(url)) return;
  if (L->nOps >= TVL_MAX_OPS) return;
  nomeDe(M->ext, nome, sizeof nome);
  atributo(M->ext, "tvg-id", tvgid, sizeof tvgid);
  atributo(M->ext, "tvg-name", tvgnome, sizeof tvgnome);
  if (!atributo(M->ext, "tvg-logo", logo, sizeof logo)) atributo(M->ext, "logo", logo, sizeof logo);
  if (!atributo(M->ext, "group-title", grupo, sizeof grupo)) snprintf(grupo, sizeof grupo, "%s", M->grp);
  if (!nome[0]) snprintf(nome, sizeof nome, "%s", tvgnome);
  if (!nome[0]) snprintf(nome, sizeof nome, "%s", "Canal");
  snprintf(ua, sizeof ua, "%s", M->ua);
  snprintf(ref, sizeof ref, "%s", M->ref);
  bar = strchr(url, '|');
  nu = bar ? (size_t)(bar - url) : strlen(url);
  if (nu >= sizeof urlLimpa) return;
  memcpy(urlLimpa, url, nu);
  urlLimpa[nu] = 0;
  if (bar) {
    char resto[1024], *q;
    snprintf(resto, sizeof resto, "%s", bar + 1);
    q = resto;
    while (*q) {
      char *e = strchr(q, '&'), *v;
      if (e) *e = 0;
      v = strchr(q, '=');
      if (v) {
        *v++ = 0;
        if (!strcasecmp(q, "user-agent")) snprintf(ua, sizeof ua, "%s", v);
        else if (!strcasecmp(q, "referer") || !strcasecmp(q, "referrer")) snprintf(ref, sizeof ref, "%s", v);
      }
      if (!e) break;
      q = e + 1;
    }
  }
  cab[0] = 0;
  if (ua[0]) snprintf(cab + strlen(cab), sizeof cab - strlen(cab), "User-Agent: %s\n", ua);
  if (ref[0]) snprintf(cab + strlen(cab), sizeof cab - strlen(cab), "Referer: %s\n", ref);
  {
    size_t i;
    for (i = 0; tvgid[i]; i++) tvgid[i] = (char)tolower((unsigned char)tvgid[i]);
    while (i && tvgid[i - 1] == ' ') tvgid[--i] = 0;
  }
  tvlista_normalizar(nome, norm, sizeof norm);
  if (tvgid[0]) snprintf(chave, sizeof chave, "%s", tvgid);
  else snprintf(chave, sizeof chave, "n:%s", norm[0] ? norm : nome);
  c = tvgid[0] ? hashAchar(M, chave) : -1;
  if (c < 0) {
    TvCanal *k;
    if (L->nCanais >= TVL_MAX_CANAIS) return;
    if (!tvgid[0] && hashAchar(M, chave) >= 0) {
      char outra[560];
      snprintf(outra, sizeof outra, "%s#%d", chave, L->nCanais);
      snprintf(chave, sizeof chave, "%s", outra);
    }
    if (L->nCanais == L->capCanais) {
      int cap = L->capCanais ? L->capCanais * 2 : 1024;
      TvCanal *nc = realloc(L->canais, sizeof(TvCanal) * (size_t)cap);
      if (!nc) return;
      L->canais = nc;
      L->capCanais = cap;
    }
    c = L->nCanais++;
    k = &L->canais[c];
    memset(k, 0, sizeof *k);
    k->nome = arenaStr(L, nome);
    k->logo = arenaStr(L, logo);
    k->grupoIdx = grupoIndice(M, grupo);
    k->grupo = L->nGrupos ? L->grupos[k->grupoIdx] : 0;
    k->tvgid = arenaStr(L, tvgid);
    k->chave = arenaStr(L, chave);
    k->nomeNorm = arenaStr(L, norm);
    k->epg = -1;
    hashPor(M, c);
  } else if (!L->canais[c].logo || !TV_S(L, L->canais[c].logo)[0]) {
    if (logo[0]) L->canais[c].logo = arenaStr(L, logo);
  }
  if (L->nOps == L->capOps) {
    int cap = L->capOps ? L->capOps * 2 : 2048;
    TvOpcao *no = realloc(L->ops, sizeof(TvOpcao) * (size_t)cap);
    int *nc = realloc(M->opCanal, sizeof(int) * (size_t)cap);
    if (!no || !nc) { if (no) L->ops = no; if (nc) M->opCanal = nc; return; }
    L->ops = no;
    M->opCanal = nc;
    L->capOps = cap;
  }
  L->ops[L->nOps].url = arenaStr(L, urlLimpa);
  L->ops[L->nOps].cab = arenaStr(L, cab);
  M->opCanal[L->nOps] = c;
  L->nOps++;
}

static void acrescentarEpg(TvLista *L, const char *v) {
  char tmp[2048], *p, *s;
  snprintf(tmp, sizeof tmp, "%s", v);
  for (p = strtok_r(tmp, ", ", &s); p; p = strtok_r(NULL, ", ", &s)) {
    size_t u = strlen(L->epgUrls);
    if (strstr(L->epgUrls, p)) continue;
    snprintf(L->epgUrls + u, sizeof L->epgUrls - u, "%s%s", u ? "\n" : "", p);
  }
}

static void linha(Montagem *M, char *l) {
  size_t n;
  while (*l == ' ' || *l == '\t' || (unsigned char)*l == 0xEF || (unsigned char)*l == 0xBB || (unsigned char)*l == 0xBF) l++;
  n = strlen(l);
  while (n && (l[n - 1] == ' ' || l[n - 1] == '\t' || l[n - 1] == '\r')) l[--n] = 0;
  if (!n) return;
  if (!strncmp(l, "#EXTM3U", 7)) {
    char u[2048];
    if (atributo(l, "url-tvg", u, sizeof u)) acrescentarEpg(M->L, u);
    if (atributo(l, "x-tvg-url", u, sizeof u)) acrescentarEpg(M->L, u);
    if (atributo(l, "tvg-url", u, sizeof u)) acrescentarEpg(M->L, u);
    return;
  }
  if (!strncmp(l, "#EXTINF", 7)) {
    snprintf(M->ext, sizeof M->ext, "%s", l);
    M->temExt = 1;
    M->ua[0] = M->ref[0] = M->grp[0] = 0;
    return;
  }
  if (!strncasecmp(l, "#EXTVLCOPT:", 11)) {
    const char *o = l + 11;
    if (!strncasecmp(o, "http-user-agent=", 16)) snprintf(M->ua, sizeof M->ua, "%s", o + 16);
    else if (!strncasecmp(o, "http-referrer=", 14)) snprintf(M->ref, sizeof M->ref, "%s", o + 14);
    else if (!strncasecmp(o, "http-referer=", 13)) snprintf(M->ref, sizeof M->ref, "%s", o + 13);
    return;
  }
  if (!strncasecmp(l, "#EXTGRP:", 8)) {
    snprintf(M->grp, sizeof M->grp, "%s", l + 8);
    return;
  }
  if (l[0] == '#') return;
  entrada(M, l);
}

static int alimentar(const char *d, size_t n, void *u) {
  Montagem *M = u;
  size_t i;
  if (M->copia) fwrite(d, 1, n, M->copia);
  M->bytes += (long long)n;
  bytesLidos = M->bytes;
  for (i = 0; i < n; i++) {
    char c = d[i];
    if (c == '\n' || c == '\r') {
      M->linha[M->nLinha] = 0;
      if (M->nLinha) linha(M, M->linha);
      M->nLinha = 0;
    } else if (M->nLinha + 1 < sizeof M->linha) M->linha[M->nLinha++] = c;
  }
  return 1;
}

static Montagem *montagemNova(void) {
  Montagem *M = calloc(1, sizeof *M);
  int i;
  if (!M) return NULL;
  M->L = calloc(1, sizeof *M->L);
  M->capHash = 1 << 16;
  M->hash = malloc(sizeof(int) * (size_t)M->capHash);
  M->capGhash = 1 << 12;
  M->ghash = malloc(sizeof(int) * (size_t)M->capGhash);
  if (!M->L || !M->hash || !M->ghash) {
    free(M->L); free(M->hash); free(M->ghash); free(M);
    return NULL;
  }
  for (i = 0; i < M->capHash; i++) M->hash[i] = -1;
  for (i = 0; i < M->capGhash; i++) M->ghash[i] = -1;
  arenaStr(M->L, "");
  return M;
}


static void injetarStreamtp(TvLista *L) {
  const char *ids[8];
  TvOpcao *no;
  int extra = 0, i, w = 0, cabOff = -1;
  for (i = 0; i < L->nCanais; i++) extra += tvstreamtp_ids(TV_S(L, L->canais[i].nomeNorm), ids, 8);
  if (!extra) return;
  no = malloc(sizeof(TvOpcao) * (size_t)(L->nOps + extra));
  if (!no) return;
  for (i = 0; i < L->nCanais; i++) {
    TvCanal *k = &L->canais[i];
    int n = tvstreamtp_ids(TV_S(L, k->nomeNorm), ids, 8), j, novo = w;
    for (j = 0; j < n; j++) {
      char u[48];
      snprintf(u, sizeof u, "stp:%s", ids[j]);
      if (cabOff < 0) cabOff = arenaStr(L, tvstreamtp_cab());
      no[w].url = arenaStr(L, u);
      no[w].cab = cabOff;
      w++;
    }
    for (j = 0; j < k->nOp; j++) no[w++] = L->ops[k->op0 + j];
    k->op0 = novo;
    k->nOp += n;
  }
  free(L->ops);
  L->ops = no;
  L->nOps = w;
  L->capOps = w;
}

static TvLista *montagemFim(Montagem *M) {
  TvLista *L = M->L;
  int *cont, i;
  TvOpcao *ord;
  if (M->nLinha) { M->linha[M->nLinha] = 0; linha(M, M->linha); M->nLinha = 0; }
  if (!L->nCanais) { listaLiberar(L); L = NULL; goto fim; }
  cont = calloc((size_t)L->nCanais + 1, sizeof(int));
  ord = malloc(sizeof(TvOpcao) * (size_t)(L->nOps ? L->nOps : 1));
  if (!cont || !ord) { free(cont); free(ord); listaLiberar(L); L = NULL; goto fim; }
  for (i = 0; i < L->nOps; i++) cont[M->opCanal[i] + 1]++;
  for (i = 0; i < L->nCanais; i++) cont[i + 1] += cont[i];
  for (i = 0; i < L->nCanais; i++) { L->canais[i].op0 = cont[i]; L->canais[i].nOp = 0; }
  for (i = 0; i < L->nOps; i++) {
    TvCanal *k = &L->canais[M->opCanal[i]];
    ord[k->op0 + k->nOp++] = L->ops[i];
  }
  free(L->ops);
  L->ops = ord;
  L->capOps = L->nOps;
  free(cont);
  injetarStreamtp(L);
  L->quando = (long long)time(NULL);
fim:
  free(M->opCanal);
  free(M->hash);
  free(M->ghash);
  free(M);
  return L;
}

static TvLista *lerArquivo(const char *caminho) {
  FILE *f = fopen(caminho, "rb");
  Montagem *M;
  char buf[65536];
  size_t n;
  if (!f) return NULL;
  M = montagemNova();
  if (!M) { fclose(f); return NULL; }
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) alimentar(buf, n, M);
  fclose(f);
  return montagemFim(M);
}

static void publicar(TvLista *L) {
  SDL_LockMutex(trava);
  if (pronta) listaLiberar(pronta);
  pronta = L;
  SDL_UnlockMutex(trava);
}

static long long idadeArquivo(const char *caminho) {
  struct stat st;
  if (stat(caminho, &st) != 0) return -1;
  return (long long)time(NULL) - (long long)st.st_mtime;
}

static int corpoParece(const char *caminho) {
  FILE *f = fopen(caminho, "rb");
  char b[512];
  size_t n;
  if (!f) return 0;
  n = fread(b, 1, sizeof b - 1, f);
  fclose(f);
  b[n] = 0;
  return strstr(b, "#EXTM3U") || strstr(b, "#EXTINF");
}

void tvlista_url_direta(const char *in, char *out, size_t n) {
  const char *p, *blob;
  if (!strncmp(in, "http://github.com/", 18)) p = in + 18;
  else if (!strncmp(in, "https://github.com/", 19)) p = in + 19;
  else if (!strncmp(in, "https://www.github.com/", 23)) p = in + 23;
  else { snprintf(out, n, "%s", in); return; }
  blob = strstr(p, "/blob/");
  if (!blob) blob = strstr(p, "/raw/");
  if (!blob) { snprintf(out, n, "%s", in); return; }
  snprintf(out, n, "https://raw.githubusercontent.com/%.*s/%s", (int)(blob - p), p, blob + (blob[1] == 'b' ? 6 : 5));
  {
    char *q = strpbrk(out, "?#");
    if (q && !strncmp(q, "?raw=true", 9)) *q = 0;
  }
}

static int fioCarga(void *u) {
  char cache[1024], tmp[1024], meta[1024], url[TVCFG_URL];
  int rede = SDL_AtomicGet(&pedidoRede);
  char *metaTxt;
  (void)u;
  tvlista_url_direta(tvcfg.lista, url, sizeof url);
  dados_caminho(cache, sizeof cache, "lista.m3u");
  dados_caminho(tmp, sizeof tmp, "lista.tmp");
  dados_caminho(meta, sizeof meta, "lista.url");
  metaTxt = dados_ler("lista.url");
  if (metaTxt && strcmp(metaTxt, url)) rede = 1;
  if (!metaTxt) rede = 1;
  free(metaTxt);
  if (!rede) {
    TvLista *L;
    SDL_AtomicSet(&estado, TVL_LOCAL);
    L = lerArquivo(cache);
    if (L) publicar(L);
    else rede = 1;
    if (L && idadeArquivo(cache) > 12 * 3600) rede = 1;
  }
  if (rede && url[0]) {
    Montagem *M = montagemNova();
    int status = 0, ok;
    long long bytes = 0;
    static const char *const cab[] = { "User-Agent: Mozilla/5.0 (SMART-TV; Linux; Tizen 5.5) TV/1.0", NULL };
    SDL_AtomicSet(&estado, TVL_REDE);
    if (!M) { SDL_AtomicSet(&estado, TVL_ERRO); SDL_AtomicSet(&ocupado, 0); return 0; }
    M->copia = fopen(tmp, "wb");
    bytesLidos = 0;
    ok = rede_baixar_fluxo(url, 120, cab, alimentar, M, 0, &status, &bytes);
    if (M->copia) fclose(M->copia);
    M->copia = NULL;
    printf("[lista] descarga ok=%d http=%d bytes=%lld\n", ok, status, bytes);
    fflush(stdout);
    if (ok && corpoParece(tmp)) {
      TvLista *L = montagemFim(M);
      if (L) {
        rename(tmp, cache);
        dados_gravar("lista.url", url);
        publicar(L);
        SDL_AtomicSet(&estado, TVL_PARADO);
      } else {
        remove(tmp);
        snprintf(erroTexto, sizeof erroTexto, "%s", "La lista no tiene canales en vivo");
        SDL_AtomicSet(&estado, TVL_ERRO);
      }
    } else {
      listaLiberar(montagemFim(M));
      remove(tmp);
      if (ok) snprintf(erroTexto, sizeof erroTexto, "%s", "La dirección no es una lista M3U");
      else if (status) snprintf(erroTexto, sizeof erroTexto, "HTTP %d", status);
      else snprintf(erroTexto, sizeof erroTexto, "%s", "Sin conexión con la lista");
      SDL_AtomicSet(&estado, TVL_ERRO);
    }
  } else if (SDL_AtomicGet(&estado) != TVL_ERRO) SDL_AtomicSet(&estado, TVL_PARADO);
  SDL_AtomicSet(&ocupado, 0);
  return 0;
}

static void disparar(int rede) {
  if (!trava) trava = SDL_CreateMutex();
  if (SDL_AtomicGet(&ocupado)) return;
  if (fio) { SDL_WaitThread(fio, NULL); fio = NULL; }
  erroTexto[0] = 0;
  SDL_AtomicSet(&ocupado, 1);
  SDL_AtomicSet(&pedidoRede, rede);
  fio = SDL_CreateThread(fioCarga, "tvlista", NULL);
  if (!fio) SDL_AtomicSet(&ocupado, 0);
}

void tvlista_iniciar(void) { if (tvcfg.lista[0]) disparar(0); }
void tvlista_recarregar(int rede) { if (tvcfg.lista[0]) disparar(rede); }

int tvlista_bombear(void) {
  TvLista *L;
  if (!trava) return 0;
  SDL_LockMutex(trava);
  L = pronta;
  pronta = NULL;
  SDL_UnlockMutex(trava);
  if (!L) return 0;
  if (atual) {
    int i;
    for (i = 0; i < L->nCanais; i++) L->canais[i].epg = -1;
  }
  listaLiberar(atual);
  atual = L;
  printf("[lista] %d canales, %d opciones, %d grupos\n", L->nCanais, L->nOps, L->nGrupos);
  fflush(stdout);
  return 1;
}

const TvLista *tvlista(void) { return atual; }
int tvlista_estado(void) { return SDL_AtomicGet(&ocupado) ? (SDL_AtomicGet(&estado) == TVL_REDE ? TVL_REDE : TVL_LOCAL) : SDL_AtomicGet(&estado); }
const char *tvlista_erro(void) { return erroTexto; }
long long tvlista_bytes(void) { return bytesLidos; }
int tvlista_n(void) { return atual ? atual->nCanais : 0; }

int tvlista_canal_por_chave(const char *chave) {
  int i;
  if (!atual || !chave || !*chave) return -1;
  for (i = 0; i < atual->nCanais; i++)
    if (!strcmp(TV_S(atual, atual->canais[i].chave), chave)) return i;
  return -1;
}

const char *tvlista_canal_nome(int i) { return atual && i >= 0 && i < atual->nCanais ? TV_S(atual, atual->canais[i].nome) : ""; }
const char *tvlista_canal_logo(int i) { return atual && i >= 0 && i < atual->nCanais ? TV_S(atual, atual->canais[i].logo) : ""; }
const char *tvlista_canal_chave(int i) { return atual && i >= 0 && i < atual->nCanais ? TV_S(atual, atual->canais[i].chave) : ""; }
const char *tvlista_canal_grupo(int i) { return atual && i >= 0 && i < atual->nCanais ? TV_S(atual, atual->canais[i].grupo) : ""; }
void tvlista_definir_epg(int canal, int epg) { if (atual && canal >= 0 && canal < atual->nCanais) atual->canais[canal].epg = epg; }
