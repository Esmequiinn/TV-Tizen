#include "tvtmdb.h"
#include "tvcfg.h"
#include "idiomacod.h"
#include "dados.h"
#include "rede.h"
#include <SDL2/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define TM_MAX 3000
#define TM_FILA 48

typedef struct {
  char *chave;
  char *poster;
  char *fundo;
  int estado;
} TmItem;

static TmItem itens[TM_MAX];
static int nItens;
static int *tabela;
static int capTabela;
static SDL_mutex *trava;
static SDL_cond *sinal;
static SDL_Thread *fio;
static int fila[TM_FILA], nFila;
static int sujo;
static Uint32 gravadoEm;

static unsigned hashStr(const char *s) {
  unsigned h = 2166136261u;
  for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
  return h;
}

static void dobrar(const char *s, char *dst, size_t n) {
  size_t o = 0;
  int esp = 1;
  while (s && *s && o + 2 < n) {
    unsigned char c = (unsigned char)*s;
    char r = 0;
    if (c == 0xC3 && s[1]) {
      unsigned char d = (unsigned char)s[1];
      if ((d >= 0xA0 && d <= 0xA5) || (d >= 0x80 && d <= 0x85)) r = 'a';
      else if ((d >= 0xA8 && d <= 0xAB) || (d >= 0x88 && d <= 0x8B)) r = 'e';
      else if ((d >= 0xAC && d <= 0xAF) || (d >= 0x8C && d <= 0x8F)) r = 'i';
      else if ((d >= 0xB2 && d <= 0xB6) || (d >= 0x92 && d <= 0x96)) r = 'o';
      else if ((d >= 0xB9 && d <= 0xBC) || (d >= 0x99 && d <= 0x9C)) r = 'u';
      else if (d == 0xB1 || d == 0x91) r = 'n';
      else if (d == 0xA7 || d == 0x87) r = 'c';
      s += 2;
    } else if (c >= 0x80) {
      s++;
      while ((*s & 0xC0) == 0x80) s++;
    } else {
      r = isalnum(c) ? (char)tolower(c) : 0;
      s++;
    }
    if (r) { dst[o++] = r; esp = 0; }
    else if (!esp) { dst[o++] = ' '; esp = 1; }
  }
  while (o && dst[o - 1] == ' ') o--;
  dst[o] = 0;
}

void tvtmdb_limpar_titulo(const char *titulo, char *dst, unsigned n) {
  char t[300], *p;
  size_t k;
  int prof = 0;
  size_t o = 0;
  static const char *const CORTE[] = { " - ", " | ", " – ", " — ", " // " };
  static const char *const FIM[] = { " en vivo", " estreno", " nuevo", " live", " new", " ao vivo", " hd", " (r)" };
  unsigned i;
  if (!n) return;
  for (p = (char *)titulo; p && *p && o + 1 < sizeof t; p++) {
    if (*p == '(' || *p == '[') { prof++; continue; }
    if (*p == ')' || *p == ']') { if (prof) prof--; continue; }
    if (!prof) t[o++] = *p;
  }
  t[o] = 0;
  for (i = 0; i < sizeof CORTE / sizeof CORTE[0]; i++) {
    char *c = strstr(t, CORTE[i]);
    if (c && c != t) *c = 0;
  }
  for (p = t; *p; p++) {
    if ((p[0] == 'S' || p[0] == 's' || p[0] == 'T' || p[0] == 't') && isdigit((unsigned char)p[1]) && (p == t || p[-1] == ' ')) {
      char *q = p + 1;
      while (isdigit((unsigned char)*q)) q++;
      if (*q == ' ') q++;
      if ((*q == 'E' || *q == 'e') && isdigit((unsigned char)q[1])) { *p = 0; break; }
    }
  }
  k = strlen(t);
  for (i = 0; i < sizeof FIM / sizeof FIM[0]; i++) {
    size_t m = strlen(FIM[i]);
    if (k >= m && !strncasecmp(t + k - m, FIM[i], m)) { t[k - m] = 0; k -= m; }
  }
  while (k && (t[k - 1] == ' ' || t[k - 1] == ':' || t[k - 1] == ',' || t[k - 1] == '-')) t[--k] = 0;
  p = t;
  while (*p == ' ') p++;
  snprintf(dst, n, "%s", p);
}

static int achar(const char *chave) {
  unsigned h;
  if (!tabela) return -1;
  h = hashStr(chave) & (unsigned)(capTabela - 1);
  while (tabela[h] >= 0) {
    if (!strcmp(itens[tabela[h]].chave, chave)) return tabela[h];
    h = (h + 1) & (unsigned)(capTabela - 1);
  }
  return -1;
}

static int novo(const char *chave, const char *poster, const char *fundo, int estado) {
  unsigned h;
  int i;
  if (!tabela) {
    capTabela = 8192;
    tabela = malloc(sizeof(int) * (size_t)capTabela);
    if (!tabela) return -1;
    for (i = 0; i < capTabela; i++) tabela[i] = -1;
  }
  if (nItens >= TM_MAX) return -1;
  i = nItens++;
  itens[i].chave = strdup(chave);
  itens[i].poster = strdup(poster ? poster : "");
  itens[i].fundo = strdup(fundo ? fundo : "");
  itens[i].estado = estado;
  h = hashStr(chave) & (unsigned)(capTabela - 1);
  while (tabela[h] >= 0) h = (h + 1) & (unsigned)(capTabela - 1);
  tabela[h] = i;
  return i;
}

static void carregar(void) {
  char *t = dados_ler("tmdb.txt"), *p;
  if (!t) return;
  for (p = t; *p;) {
    char *fim = strchr(p, '\n'), *a, *b;
    if (fim) *fim = 0;
    a = strchr(p, '\t');
    b = a ? strchr(a + 1, '\t') : NULL;
    if (a && b) {
      *a = 0;
      *b = 0;
      if (achar(p) < 0) novo(p, a + 1, b + 1, 2);
    }
    if (!fim) break;
    p = fim + 1;
  }
  free(t);
}

static void gravar(void) {
  size_t cap = 64, u = 0;
  char *b;
  int i;
  SDL_LockMutex(trava);
  for (i = 0; i < nItens; i++) if (itens[i].estado == 2) cap += strlen(itens[i].chave) + strlen(itens[i].poster) + strlen(itens[i].fundo) + 4;
  b = malloc(cap);
  if (b) {
    b[0] = 0;
    for (i = 0; i < nItens; i++)
      if (itens[i].estado == 2)
        u += (size_t)snprintf(b + u, cap - u, "%s\t%s\t%s\n", itens[i].chave, itens[i].poster, itens[i].fundo);
  }
  sujo = 0;
  SDL_UnlockMutex(trava);
  if (b) { dados_gravar("tmdb.txt", b); free(b); }
}

static void codificar(const char *s, char *dst, size_t n) {
  static const char H[] = "0123456789ABCDEF";
  size_t o = 0;
  for (; *s && o + 4 < n; s++) {
    unsigned char c = (unsigned char)*s;
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') dst[o++] = (char)c;
    else { dst[o++] = '%'; dst[o++] = H[c >> 4]; dst[o++] = H[c & 15]; }
  }
  dst[o] = 0;
}

static int campo(const char *ini, const char *fim, const char *nome, char *dst, size_t n) {
  char chave[48];
  const char *p, *v;
  size_t m = 0;
  snprintf(chave, sizeof chave, "\"%s\":", nome);
  dst[0] = 0;
  p = strstr(ini, chave);
  if (!p || p >= fim) return 0;
  v = p + strlen(chave);
  while (*v == ' ') v++;
  if (*v != '"') return 0;
  v++;
  while (*v && *v != '"' && v < fim && m + 1 < n) {
    if (*v == '\\' && v[1]) v++;
    dst[m++] = *v++;
  }
  dst[m] = 0;
  return 1;
}

static void consultar(const char *chave, const char *consulta, char *poster, size_t np, char *fundo, size_t nf) {
  char url[1400], q[600], cabA[300];
  const char *cab[3] = { NULL, NULL, NULL };
  const char *lang = tvcfg.idioma == IDIOMA_EN ? "en-US" : tvcfg.idioma == IDIOMA_PT ? "pt-BR" : "es-MX";
  char chaveApi[160];
  char *corpo, *p;
  poster[0] = fundo[0] = 0;
  snprintf(chaveApi, sizeof chaveApi, "%s", tvcfg.tmdb);
  if (!chaveApi[0]) return;
  codificar(consulta, q, sizeof q);
  if (strlen(chaveApi) > 48) {
    snprintf(cabA, sizeof cabA, "Authorization: Bearer %s", chaveApi);
    cab[0] = cabA;
    cab[1] = "Accept: application/json";
    snprintf(url, sizeof url, "https://api.themoviedb.org/3/search/multi?language=%s&include_adult=false&query=%s", lang, q);
  } else {
    cab[0] = "Accept: application/json";
    snprintf(url, sizeof url, "https://api.themoviedb.org/3/search/multi?api_key=%s&language=%s&include_adult=false&query=%s", chaveApi, lang, q);
  }
  corpo = rede_baixar_com(url, 15, cab);
  if (!corpo) return;
  p = strstr(corpo, "\"results\"");
  p = p ? strchr(p, '[') : NULL;
  while (p && *p) {
    const char *ini, *fim;
    int prof = 0, aspas = 0;
    char tipo[16], nome[300], orig[300], pp[200], bp[200], fn[300], fo[300];
    while (*p && *p != '{' && *p != ']') p++;
    if (*p != '{') break;
    ini = p;
    for (; *p; p++) {
      if (aspas) { if (*p == '\\' && p[1]) p++; else if (*p == '"') aspas = 0; continue; }
      if (*p == '"') aspas = 1;
      else if (*p == '{') prof++;
      else if (*p == '}' && --prof == 0) { p++; break; }
    }
    fim = p;
    campo(ini, fim, "media_type", tipo, sizeof tipo);
    if (strcmp(tipo, "tv") && strcmp(tipo, "movie")) continue;
    if (!campo(ini, fim, "name", nome, sizeof nome)) campo(ini, fim, "title", nome, sizeof nome);
    if (!campo(ini, fim, "original_name", orig, sizeof orig)) campo(ini, fim, "original_title", orig, sizeof orig);
    campo(ini, fim, "poster_path", pp, sizeof pp);
    campo(ini, fim, "backdrop_path", bp, sizeof bp);
    dobrar(nome, fn, sizeof fn);
    dobrar(orig, fo, sizeof fo);
    if (strcmp(fn, chave) && strcmp(fo, chave)) continue;
    if (!pp[0] && !bp[0]) continue;
    if (pp[0]) snprintf(poster, np, "https://image.tmdb.org/t/p/w342%s", pp);
    if (bp[0]) snprintf(fundo, nf, "https://image.tmdb.org/t/p/w780%s", bp);
    break;
  }
  free(corpo);
}

static int trabalhar(void *u) {
  (void)u;
  for (;;) {
    int i;
    char chave[300], consulta[300], poster[400], fundo[400];
    SDL_LockMutex(trava);
    while (!nFila) SDL_CondWait(sinal, trava);
    i = fila[0];
    memmove(&fila[0], &fila[1], sizeof(int) * (size_t)(nFila - 1));
    nFila--;
    snprintf(chave, sizeof chave, "%s", itens[i].chave);
    snprintf(consulta, sizeof consulta, "%s", itens[i].poster);
    SDL_UnlockMutex(trava);
    consultar(chave, consulta, poster, sizeof poster, fundo, sizeof fundo);
    SDL_LockMutex(trava);
    free(itens[i].poster);
    free(itens[i].fundo);
    itens[i].poster = strdup(poster);
    itens[i].fundo = strdup(fundo);
    itens[i].estado = 2;
    sujo = 1;
    SDL_UnlockMutex(trava);
  }
  return 0;
}

void tvtmdb_iniciar(void) {
  if (trava) return;
  trava = SDL_CreateMutex();
  sinal = SDL_CreateCond();
  carregar();
  fio = SDL_CreateThread(trabalhar, "tvtmdb", NULL);
}

int tvtmdb_arte(const char *titulo, const char **poster, const char **fundo) {
  char limpo[300], chave[300];
  int i, r = 0;
  if (poster) *poster = NULL;
  if (fundo) *fundo = NULL;
  if (!trava || !titulo || !*titulo) return 0;
  if (sujo && SDL_GetTicks() - gravadoEm > 20000) { gravadoEm = SDL_GetTicks(); gravar(); }
  tvtmdb_limpar_titulo(titulo, limpo, sizeof limpo);
  dobrar(limpo, chave, sizeof chave);
  if (strlen(chave) < 2) return 0;
  SDL_LockMutex(trava);
  i = achar(chave);
  if (i < 0 && tvcfg.tmdb[0] && nFila < TM_FILA) {
    i = novo(chave, limpo, "", 1);
    if (i >= 0) { fila[nFila++] = i; SDL_CondSignal(sinal); }
  }
  if (i >= 0 && itens[i].estado == 2) {
    if (poster && itens[i].poster[0]) *poster = itens[i].poster;
    if (fundo && itens[i].fundo[0]) *fundo = itens[i].fundo;
    r = (itens[i].poster[0] || itens[i].fundo[0]) ? 1 : -1;
  }
  SDL_UnlockMutex(trava);
  return r;
}
