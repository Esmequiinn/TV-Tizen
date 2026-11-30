#include "tvguia.h"
#include "tvcfg.h"
#include "xmltv.h"
#include "dados.h"
#include "rede.h"
#include <SDL2/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TVG_ANTES (4LL * 3600)
#define TVG_DEPOIS (30LL * 3600)
#define TVG_DESC 420
#define TVG_MAGICA 0x32475654u

typedef struct {
  char **s;
  int cap, n;
} Conj;

typedef struct {
  TvGuia *G;
  Conj ids, nomes;
  int *gh;
  int capGh;
  long long agora;
  int achados;
} Carga;

static TvGuia *atual, *pronta;
static SDL_mutex *trava;
static SDL_Thread *fio;
static SDL_atomic_t ocupado, estado;
static volatile long long bytesLidos;
static char erroTexto[256];
static char urlsJob[8192];
static Conj jobIds, jobNomes;
static long long ultimoPedido;

static int *mapId, *mapNome;
static int capMap;

static unsigned hashStr(const char *s) {
  unsigned h = 2166136261u;
  for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
  return h;
}

static void conjLimpar(Conj *c) {
  int i;
  for (i = 0; i < c->cap; i++) free(c->s[i]);
  free(c->s);
  memset(c, 0, sizeof *c);
}

static void conjCriar(Conj *c, int n) {
  int cap = 1024;
  while (cap < n * 2 + 2) cap *= 2;
  c->s = calloc((size_t)cap, sizeof(char *));
  c->cap = c->s ? cap : 0;
  c->n = 0;
}

static void conjPor(Conj *c, const char *s) {
  unsigned h;
  if (!c->cap || !s || !*s || c->n * 2 >= c->cap) return;
  h = hashStr(s) & (unsigned)(c->cap - 1);
  while (c->s[h]) {
    if (!strcmp(c->s[h], s)) return;
    h = (h + 1) & (unsigned)(c->cap - 1);
  }
  c->s[h] = strdup(s);
  if (c->s[h]) c->n++;
}

static int conjTem(const Conj *c, const char *s) {
  unsigned h;
  if (!c->cap || !s || !*s) return 0;
  h = hashStr(s) & (unsigned)(c->cap - 1);
  while (c->s[h]) {
    if (!strcmp(c->s[h], s)) return 1;
    h = (h + 1) & (unsigned)(c->cap - 1);
  }
  return 0;
}

static int arenaAdd(TvGuia *G, const char *s, size_t n) {
  int off;
  if (G->nArena + n + 1 > G->capArena) {
    size_t cap = G->capArena ? G->capArena * 2 : 1 << 20;
    char *na;
    while (cap < G->nArena + n + 1) cap *= 2;
    na = realloc(G->arena, cap);
    if (!na) return 0;
    G->arena = na;
    G->capArena = cap;
  }
  off = (int)G->nArena;
  memcpy(G->arena + off, s, n);
  G->arena[off + n] = 0;
  G->nArena += n + 1;
  return off;
}

static int arenaStr(TvGuia *G, const char *s) {
  if (!s || !*s) return 0;
  return arenaAdd(G, s, strlen(s));
}

static void guiaLiberar(TvGuia *G) {
  if (!G) return;
  free(G->arena);
  free(G->c);
  free(G->p);
  free(G);
}

static void dobrar(const char *s, char *dst, size_t n) {
  size_t o = 0;
  if (!n) return;
  while (s && *s && o + 2 < n) {
    unsigned char c = (unsigned char)*s;
    if (c == 0xC3 && s[1]) {
      unsigned char d = (unsigned char)s[1];
      char r = 0;
      if ((d >= 0xA0 && d <= 0xA5) || (d >= 0x80 && d <= 0x85)) r = 'a';
      else if ((d >= 0xA8 && d <= 0xAB) || (d >= 0x88 && d <= 0x8B)) r = 'e';
      else if ((d >= 0xAC && d <= 0xAF) || (d >= 0x8C && d <= 0x8F)) r = 'i';
      else if ((d >= 0xB2 && d <= 0xB6) || (d >= 0x92 && d <= 0x96)) r = 'o';
      else if ((d >= 0xB9 && d <= 0xBC) || (d >= 0x99 && d <= 0x9C)) r = 'u';
      else if (d == 0xB1 || d == 0x91) r = 'n';
      else if (d == 0xA7 || d == 0x87) r = 'c';
      dst[o++] = r ? r : ' ';
      s += 2;
      continue;
    }
    if (c >= 0x80) { dst[o++] = ' '; s++; while ((*s & 0xC0) == 0x80) s++; continue; }
    dst[o++] = isalnum(c) ? (char)tolower(c) : (c == '.' || c == '-' ? (char)c : ' ');
    s++;
  }
  dst[o] = 0;
}

static int contem(const char *s, const char *const *lista, int n) {
  int i;
  for (i = 0; i < n; i++) if (strstr(s, lista[i])) return 1;
  return 0;
}

int tvguia_texto_futebol(const char *titulo, const char *cat, const char *desc) {
  static const char *const NAO[] = { "futbol americano", "american football", "nfl", "ncaa", "college football", "cfl ",
                                     "rugby", "futebol americano", "fantasy football", "flag football", "beach soccer" };
  static const char *const CAT[] = { "futbol", "soccer", "futebol", "calcio", "football" };
  static const char *const LIGAS[] = { "liga mx", "premier league", "laliga", "la liga", "champions league", "liga de campeones",
                                       "europa league", "conference league", "serie a", "bundesliga", "ligue 1", "mls",
                                       "libertadores", "sudamericana", "concacaf", "copa america", "eurocopa", "mundial",
                                       "fifa", "uefa", "liga expansion", "liga premier", "copa del rey", "fa cup", "brasileirao",
                                       "liga profesional", "eredivisie", "liga portugal", "saudi pro", "copa mx", "leagues cup",
                                       "futbol", "futebol", "soccer", "liga betplay", "primera division", "championship",
                                       "copa do brasil", "carabao", "supercopa", "liga f", "nwsl", "femenil" };
  static const char *const VIVO[] = { "en vivo", "en directo", "live", "ao vivo", "partido", "jornada", "match", "final",
                                      "semifinal", "cuartos" };
  char t[400], c[240], d[200];
  int catSoc, liga, duelo;
  dobrar(titulo ? titulo : "", t + 1, sizeof t - 2);
  t[0] = ' ';
  strcat(t, " ");
  dobrar(cat ? cat : "", c, sizeof c);
  dobrar(desc ? desc : "", d, sizeof d);
  if (contem(t, NAO, 11) || contem(c, NAO, 11)) return 0;
  catSoc = contem(c, CAT, 5);
  liga = contem(t, LIGAS, (int)(sizeof LIGAS / sizeof LIGAS[0])) || contem(c, LIGAS, (int)(sizeof LIGAS / sizeof LIGAS[0])) ||
         contem(d, LIGAS, (int)(sizeof LIGAS / sizeof LIGAS[0]));
  if (!catSoc && !liga) return 0;
  duelo = strstr(t, " vs ") || strstr(t, " vs. ") || strstr(t, " v ") || strstr(t, " x ") || strstr(t, " v. ");
  if (!duelo && catSoc && strstr(t, " - ")) duelo = 1;
  if (duelo) return 1;
  if (catSoc && contem(t, VIVO, (int)(sizeof VIVO / sizeof VIVO[0]))) return 1;
  return 0;
}

static int gcAchar(Carga *K, const char *id) {
  unsigned h = hashStr(id) & (unsigned)(K->capGh - 1);
  while (K->gh[h] >= 0) {
    if (!strcmp(TG_S(K->G, K->G->c[K->gh[h]].id), id)) return K->gh[h];
    h = (h + 1) & (unsigned)(K->capGh - 1);
  }
  return -1;
}

static int gcNovo(Carga *K, const char *id, const char *nome, const char *norm) {
  TvGuia *G = K->G;
  unsigned h;
  TvGCanal *c;
  if (G->nc * 2 >= K->capGh) return -1;
  if (G->nc == G->capc) {
    int cap = G->capc ? G->capc * 2 : 512;
    TvGCanal *nc = realloc(G->c, sizeof(TvGCanal) * (size_t)cap);
    if (!nc) return -1;
    G->c = nc;
    G->capc = cap;
  }
  c = &G->c[G->nc];
  memset(c, 0, sizeof *c);
  c->id = arenaStr(G, id);
  c->nome = arenaStr(G, nome);
  c->norm = arenaStr(G, norm);
  h = hashStr(id) & (unsigned)(K->capGh - 1);
  while (K->gh[h] >= 0) h = (h + 1) & (unsigned)(K->capGh - 1);
  K->gh[h] = G->nc;
  return G->nc++;
}

static void minusc(const char *s, char *dst, size_t n) {
  size_t i;
  for (i = 0; s[i] && i + 1 < n; i++) dst[i] = (char)tolower((unsigned char)s[i]);
  dst[i] = 0;
  while (i && dst[i - 1] == ' ') dst[--i] = 0;
}

static void cbCanal(const char *id, const char *const *nomes, int nNomes, void *u) {
  Carga *K = u;
  char low[200], norm[256];
  int i, quer = 0;
  minusc(id, low, sizeof low);
  if (gcAchar(K, low) >= 0) return;
  if (conjTem(&K->ids, low)) quer = 1;
  norm[0] = 0;
  for (i = 0; i < nNomes; i++) {
    char n2[256];
    tvlista_normalizar(nomes[i], n2, sizeof n2);
    if (!norm[0]) snprintf(norm, sizeof norm, "%s", n2);
    if (!quer && conjTem(&K->nomes, n2)) { quer = 1; snprintf(norm, sizeof norm, "%s", n2); }
  }
  if (!quer) return;
  gcNovo(K, low, nNomes ? nomes[0] : id, norm);
}

static void cbIcone(const char *id, const char *src, void *u) {
  Carga *K = u;
  char low[200];
  int g;
  minusc(id, low, sizeof low);
  g = gcAchar(K, low);
  if (g >= 0 && !K->G->c[g].icone) K->G->c[g].icone = arenaStr(K->G, src);
}

static void espacos(const char *s, char *dst, size_t n) {
  size_t o = 0;
  int esp = 0;
  for (; s && *s && o + 1 < n; s++) {
    if (*s == '\n' || *s == '\r' || *s == '\t' || *s == ' ') { esp = o > 0; continue; }
    if (esp && o + 2 < n) dst[o++] = ' ';
    esp = 0;
    dst[o++] = *s;
  }
  dst[o] = 0;
}

static void cbPrograma(const XmltvProg *p, void *u) {
  Carga *K = u;
  TvGuia *G = K->G;
  char low[200], desc[TVG_DESC + 8];
  long long fim;
  int g;
  TvProg *q;
  if (!p->ini) return;
  fim = p->fim > p->ini ? p->fim : p->ini + 1800;
  if (fim < K->agora - TVG_ANTES || p->ini > K->agora + TVG_DEPOIS) return;
  minusc(p->canal, low, sizeof low);
  g = gcAchar(K, low);
  if (g < 0) {
    if (!conjTem(&K->ids, low)) return;
    g = gcNovo(K, low, p->canal, "");
    if (g < 0) return;
  }
  if (G->np == G->capp) {
    int cap = G->capp ? G->capp * 2 : 8192;
    TvProg *np = realloc(G->p, sizeof(TvProg) * (size_t)cap);
    if (!np) return;
    G->p = np;
    G->capp = cap;
  }
  q = &G->p[G->np++];
  memset(q, 0, sizeof *q);
  q->ini = p->ini;
  q->fim = fim;
  q->canal = g;
  {
    char t[300];
    espacos(p->titulo, t, sizeof t);
    q->titulo = arenaStr(G, t);
    espacos(p->sub, t, sizeof t);
    q->sub = arenaStr(G, t);
  }
  espacos(p->desc, desc, sizeof desc);
  if (strlen(desc) > TVG_DESC) {
    char *e = desc + TVG_DESC;
    *e = 0;
    while (e > desc && (*e & 0xC0) == 0x80) *e-- = 0;
    strcat(desc, "…");
  }
  q->desc = arenaStr(G, desc);
  q->cat = arenaStr(G, p->cat);
  q->icone = arenaStr(G, p->icone);
  q->futebol = tvguia_texto_futebol(p->titulo, p->cat, p->desc);
  K->achados++;
}

static int cmpProg(const void *a, const void *b) {
  const TvProg *x = a, *y = b;
  if (x->canal != y->canal) return x->canal < y->canal ? -1 : 1;
  if (x->ini != y->ini) return x->ini < y->ini ? -1 : 1;
  return 0;
}

static void finalizar(TvGuia *G) {
  int i, j = 0, k;
  if (G->np) qsort(G->p, (size_t)G->np, sizeof(TvProg), cmpProg);
  for (i = 0; i < G->np; i++) {
    if (j && G->p[j - 1].canal == G->p[i].canal && G->p[i].ini < G->p[j - 1].fim - 60) continue;
    G->p[j++] = G->p[i];
  }
  G->np = j;
  for (k = 0; k < G->nc; k++) { G->c[k].p0 = 0; G->c[k].np = 0; }
  for (i = G->np - 1; i >= 0; i--) { G->c[G->p[i].canal].p0 = i; G->c[G->p[i].canal].np++; }
  G->quando = (long long)time(NULL);
}

static int alimentar(const char *d, size_t n, void *u) {
  Xmltv *x = u;
  bytesLidos += (long long)n;
  return xmltv_alimentar(x, d, n) ? 1 : 0;
}

static int gravarCache(const TvGuia *G) {
  char cam[1024], tmp[1024];
  FILE *f;
  unsigned cab[8];
  int ok;
  if (!dados_caminho(cam, sizeof cam, "guia.bin") || !dados_caminho(tmp, sizeof tmp, "guia.tmp")) return 0;
  f = fopen(tmp, "wb");
  if (!f) return 0;
  cab[0] = TVG_MAGICA;
  cab[1] = G->sig;
  cab[2] = (unsigned)(G->quando & 0xffffffffu);
  cab[3] = (unsigned)((unsigned long long)G->quando >> 32);
  cab[4] = (unsigned)G->nArena;
  cab[5] = (unsigned)G->nc;
  cab[6] = (unsigned)G->np;
  cab[7] = (unsigned)sizeof(TvProg);
  ok = fwrite(cab, sizeof cab, 1, f) == 1 && fwrite(G->arena, 1, G->nArena, f) == G->nArena &&
       (!G->nc || fwrite(G->c, sizeof(TvGCanal), (size_t)G->nc, f) == (size_t)G->nc) &&
       (!G->np || fwrite(G->p, sizeof(TvProg), (size_t)G->np, f) == (size_t)G->np);
  if (fclose(f) != 0) ok = 0;
  if (ok) rename(tmp, cam);
  else remove(tmp);
  return ok;
}

static TvGuia *lerCache(void) {
  char cam[1024];
  FILE *f;
  unsigned cab[8];
  TvGuia *G;
  if (!dados_caminho(cam, sizeof cam, "guia.bin")) return NULL;
  f = fopen(cam, "rb");
  if (!f) return NULL;
  if (fread(cab, sizeof cab, 1, f) != 1 || cab[0] != TVG_MAGICA || cab[7] != sizeof(TvProg)) { fclose(f); return NULL; }
  G = calloc(1, sizeof *G);
  if (!G) { fclose(f); return NULL; }
  G->sig = cab[1];
  G->quando = (long long)cab[2] | ((long long)cab[3] << 32);
  G->nArena = G->capArena = cab[4];
  G->nc = G->capc = (int)cab[5];
  G->np = G->capp = (int)cab[6];
  G->arena = malloc(G->nArena ? G->nArena : 1);
  G->c = malloc(sizeof(TvGCanal) * (size_t)(G->nc ? G->nc : 1));
  G->p = malloc(sizeof(TvProg) * (size_t)(G->np ? G->np : 1));
  if (!G->arena || !G->c || !G->p || fread(G->arena, 1, G->nArena, f) != G->nArena ||
      (G->nc && fread(G->c, sizeof(TvGCanal), (size_t)G->nc, f) != (size_t)G->nc) ||
      (G->np && fread(G->p, sizeof(TvProg), (size_t)G->np, f) != (size_t)G->np)) {
    fclose(f);
    guiaLiberar(G);
    return NULL;
  }
  fclose(f);
  return G;
}

static void publicar(TvGuia *G) {
  SDL_LockMutex(trava);
  if (pronta) guiaLiberar(pronta);
  pronta = G;
  SDL_UnlockMutex(trava);
}

static int fioCache(void *u) {
  TvGuia *G;
  (void)u;
  SDL_AtomicSet(&estado, TVG_LOCAL);
  G = lerCache();
  if (G) publicar(G);
  SDL_AtomicSet(&estado, TVG_PARADO);
  SDL_AtomicSet(&ocupado, 0);
  return 0;
}

static int fioRede(void *u) {
  Carga K;
  Xmltv x;
  char *urls = urlsJob, *p, *s;
  int algum = 0, ultimoStatus = 0, i;
  static const char *const cab[] = { "User-Agent: Mozilla/5.0 (SMART-TV; Linux; Tizen 5.5) TV/1.0", NULL };
  (void)u;
  memset(&K, 0, sizeof K);
  K.G = calloc(1, sizeof *K.G);
  K.capGh = 1 << 15;
  K.gh = malloc(sizeof(int) * (size_t)K.capGh);
  K.ids = jobIds;
  K.nomes = jobNomes;
  memset(&jobIds, 0, sizeof jobIds);
  memset(&jobNomes, 0, sizeof jobNomes);
  K.agora = (long long)time(NULL);
  if (!K.G || !K.gh) goto erro;
  for (i = 0; i < K.capGh; i++) K.gh[i] = -1;
  arenaAdd(K.G, "", 0);
  SDL_AtomicSet(&estado, TVG_REDE);
  bytesLidos = 0;
  for (p = strtok_r(urls, "\n", &s); p; p = strtok_r(NULL, "\n", &s)) {
    int status = 0, ok;
    long long bytes = 0;
    char direta[2048];
    while (*p == ' ') p++;
    if (!*p) continue;
    tvlista_url_direta(p, direta, sizeof direta);
    memset(&x, 0, sizeof x);
    x.canal = cbCanal;
    x.icone = cbIcone;
    x.programa2 = cbPrograma;
    x.u = &K;
    if (!xmltv_iniciar(&x)) continue;
    ok = rede_baixar_fluxo(direta, 180, cab, alimentar, &x, 0, &status, &bytes);
    printf("[guia] fuente ok=%d http=%d bytes=%lld canales=%d programas=%d\n", ok, status, bytes, K.G->nc, K.G->np);
    fflush(stdout);
    xmltv_fim(&x);
    if (ok) algum = 1;
    else ultimoStatus = status;
  }
  if (!algum || !K.G->np) {
    if (algum) snprintf(erroTexto, sizeof erroTexto, "%s", "La guía no coincide con tus canales");
    else if (ultimoStatus) snprintf(erroTexto, sizeof erroTexto, "HTTP %d", ultimoStatus);
    else snprintf(erroTexto, sizeof erroTexto, "%s", "Sin conexión con la guía");
    goto erro;
  }
  K.G->sig = hashStr(tvcfg.epg[0] ? tvcfg.epg : "auto");
  finalizar(K.G);
  gravarCache(K.G);
  publicar(K.G);
  K.G = NULL;
  SDL_AtomicSet(&estado, TVG_PARADO);
  goto fim;
erro:
  guiaLiberar(K.G);
  SDL_AtomicSet(&estado, TVG_ERRO);
fim:
  free(K.gh);
  conjLimpar(&K.ids);
  conjLimpar(&K.nomes);
  SDL_AtomicSet(&ocupado, 0);
  return 0;
}

static void esperar(void) {
  if (fio) { SDL_WaitThread(fio, NULL); fio = NULL; }
}

void tvguia_iniciar(void) {
  if (!trava) trava = SDL_CreateMutex();
  if (SDL_AtomicGet(&ocupado)) return;
  esperar();
  SDL_AtomicSet(&ocupado, 1);
  fio = SDL_CreateThread(fioCache, "tvguiac", NULL);
  if (!fio) SDL_AtomicSet(&ocupado, 0);
}

void tvguia_atualizar(const TvLista *L, int forcar) {
  int i;
  unsigned sig = hashStr(tvcfg.epg[0] ? tvcfg.epg : "auto");
  if (!trava) trava = SDL_CreateMutex();
  if (!L || SDL_AtomicGet(&ocupado)) return;
  if (!forcar && atual && atual->sig == sig && (long long)time(NULL) - atual->quando < 6 * 3600) return;
  if (!forcar && ultimoPedido && (long long)time(NULL) - ultimoPedido < 1800) return;
  ultimoPedido = (long long)time(NULL);
  esperar();
  urlsJob[0] = 0;
  if (tvcfg.epg[0]) {
    const char *s;
    size_t o = 0;
    for (s = tvcfg.epg; *s && o + 1 < sizeof urlsJob; s++) urlsJob[o++] = (*s == ',' || *s == ' ' || *s == '\t' || *s == '\r') ? '\n' : *s;
    urlsJob[o] = 0;
  } else snprintf(urlsJob, sizeof urlsJob, "%s", L->epgUrls);
  if (!urlsJob[0]) {
    snprintf(erroTexto, sizeof erroTexto, "%s", "Sin guía: agrega una en Ajustes");
    SDL_AtomicSet(&estado, TVG_ERRO);
    return;
  }
  conjCriar(&jobIds, L->nCanais);
  conjCriar(&jobNomes, L->nCanais);
  for (i = 0; i < L->nCanais; i++) {
    conjPor(&jobIds, TV_S(L, L->canais[i].tvgid));
    conjPor(&jobNomes, TV_S(L, L->canais[i].nomeNorm));
  }
  erroTexto[0] = 0;
  SDL_AtomicSet(&ocupado, 1);
  fio = SDL_CreateThread(fioRede, "tvguiar", NULL);
  if (!fio) {
    SDL_AtomicSet(&ocupado, 0);
    conjLimpar(&jobIds);
    conjLimpar(&jobNomes);
  }
}

int tvguia_bombear(void) {
  TvGuia *G;
  if (!trava) return 0;
  SDL_LockMutex(trava);
  G = pronta;
  pronta = NULL;
  SDL_UnlockMutex(trava);
  if (!G) return 0;
  guiaLiberar(atual);
  atual = G;
  free(mapId);
  free(mapNome);
  mapId = mapNome = NULL;
  capMap = 0;
  printf("[guia] %d canales, %d programas\n", G->nc, G->np);
  fflush(stdout);
  return 1;
}

const TvGuia *tvguia(void) { return atual; }
int tvguia_estado(void) { return SDL_AtomicGet(&ocupado) ? SDL_AtomicGet(&estado) : SDL_AtomicGet(&estado); }
const char *tvguia_erro(void) { return erroTexto; }
long long tvguia_bytes(void) { return bytesLidos; }

static void construirMapas(void) {
  int i;
  if (!atual || mapId) return;
  capMap = 1024;
  while (capMap < atual->nc * 2 + 2) capMap *= 2;
  mapId = malloc(sizeof(int) * (size_t)capMap);
  mapNome = malloc(sizeof(int) * (size_t)capMap);
  if (!mapId || !mapNome) { free(mapId); free(mapNome); mapId = mapNome = NULL; return; }
  for (i = 0; i < capMap; i++) mapId[i] = mapNome[i] = -1;
  for (i = 0; i < atual->nc; i++) {
    const char *id = TG_S(atual, atual->c[i].id), *nm = TG_S(atual, atual->c[i].norm);
    unsigned h;
    if (*id) {
      h = hashStr(id) & (unsigned)(capMap - 1);
      while (mapId[h] >= 0) h = (h + 1) & (unsigned)(capMap - 1);
      mapId[h] = i;
    }
    if (*nm) {
      h = hashStr(nm) & (unsigned)(capMap - 1);
      while (mapNome[h] >= 0) {
        if (!strcmp(TG_S(atual, atual->c[mapNome[h]].norm), nm)) break;
        h = (h + 1) & (unsigned)(capMap - 1);
      }
      if (mapNome[h] < 0) mapNome[h] = i;
    }
  }
}

static int acharEm(int *mapa, int norma, const char *s) {
  unsigned h;
  if (!mapa || !s || !*s) return -1;
  h = hashStr(s) & (unsigned)(capMap - 1);
  while (mapa[h] >= 0) {
    const TvGCanal *c = &atual->c[mapa[h]];
    if (!strcmp(TG_S(atual, norma ? c->norm : c->id), s)) return mapa[h];
    h = (h + 1) & (unsigned)(capMap - 1);
  }
  return -1;
}

void tvguia_mapear(const TvLista *L) {
  int i, n = 0;
  if (!L) return;
  if (!atual) {
    for (i = 0; i < L->nCanais; i++) tvlista_definir_epg(i, -1);
    return;
  }
  construirMapas();
  for (i = 0; i < L->nCanais; i++) {
    const TvCanal *c = &L->canais[i];
    int g = acharEm(mapId, 0, TV_S(L, c->tvgid));
    if (g < 0) g = acharEm(mapNome, 1, TV_S(L, c->nomeNorm));
    if (g >= 0 && !atual->c[g].np) g = -1;
    tvlista_definir_epg(i, g);
    if (g >= 0) n++;
  }
  printf("[guia] %d de %d canales con guía\n", n, L->nCanais);
  fflush(stdout);
}

int tvguia_prog_em(int epg, long long t) {
  const TvGCanal *c;
  int lo, hi;
  if (!atual || epg < 0 || epg >= atual->nc) return -1;
  c = &atual->c[epg];
  lo = c->p0;
  hi = c->p0 + c->np - 1;
  while (lo <= hi) {
    int m = (lo + hi) / 2;
    const TvProg *p = &atual->p[m];
    if (t < p->ini) hi = m - 1;
    else if (t >= p->fim) lo = m + 1;
    else return m;
  }
  return -1;
}

int tvguia_progs(int epg, int *p0) {
  if (!atual || epg < 0 || epg >= atual->nc) { if (p0) *p0 = 0; return 0; }
  if (p0) *p0 = atual->c[epg].p0;
  return atual->c[epg].np;
}

const TvProg *tvguia_prog(int i) { return atual && i >= 0 && i < atual->np ? &atual->p[i] : NULL; }
const char *tvguia_str(int off) { return atual ? TG_S(atual, off) : ""; }
