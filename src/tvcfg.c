#include "tvcfg.h"
#include "dados.h"
#include "idiomacod.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

TvCfg tvcfg;

static TvRecente recentes[TV_RECENTES_MAX];
static int nRecentes, recentesLidos;
static TvAviso avisos[TV_AVISOS_MAX];
static int nAvisos, avisosLidos;

static void copiar(char *dst, size_t n, const char *s, size_t len) {
  if (len >= n) len = n - 1;
  memcpy(dst, s, len);
  dst[len] = 0;
}

void tvcfg_carregar(void) {
  char *t = dados_ler("tv.cfg"), *p;
  memset(&tvcfg, 0, sizeof tvcfg);
  tvcfg.idioma = IDIOMA_ES;
  if (!t) return;
  for (p = t; *p;) {
    char *fim = strchr(p, '\n'), *igual;
    size_t n = fim ? (size_t)(fim - p) : strlen(p);
    if (n && p[n - 1] == '\r') n--;
    igual = memchr(p, '=', n);
    if (igual) {
      size_t k = (size_t)(igual - p), v = n - k - 1;
      const char *val = igual + 1;
      if (k == 5 && !strncmp(p, "lista", 5)) copiar(tvcfg.lista, sizeof tvcfg.lista, val, v);
      else if (k == 3 && !strncmp(p, "epg", 3)) copiar(tvcfg.epg, sizeof tvcfg.epg, val, v);
      else if (k == 4 && !strncmp(p, "tmdb", 4)) copiar(tvcfg.tmdb, sizeof tvcfg.tmdb, val, v);
      else if (k == 6 && !strncmp(p, "idioma", 6)) tvcfg.idioma = atoi(val);
      else if (k == 3 && !strncmp(p, "h12", 3)) tvcfg.h12 = atoi(val);
      else if (k == 7 && !strncmp(p, "aspecto", 7)) tvcfg.aspecto = atoi(val);
      else if (k == 6 && !strncmp(p, "ultimo", 6)) copiar(tvcfg.ultimo, sizeof tvcfg.ultimo, val, v);
      else if (k == 8 && !strncmp(p, "anterior", 8)) copiar(tvcfg.anterior, sizeof tvcfg.anterior, val, v);
      else if (k == 5 && !strncmp(p, "grupo", 5)) copiar(tvcfg.grupo, sizeof tvcfg.grupo, val, v);
    }
    if (!fim) break;
    p = fim + 1;
  }
  free(t);
  if (tvcfg.idioma != IDIOMA_ES && tvcfg.idioma != IDIOMA_EN && tvcfg.idioma != IDIOMA_PT) tvcfg.idioma = IDIOMA_ES;
}

void tvcfg_salvar(void) {
  size_t n = sizeof tvcfg + 256;
  char *b = malloc(n);
  if (!b) return;
  snprintf(b, n, "lista=%s\nepg=%s\ntmdb=%s\nidioma=%d\nh12=%d\naspecto=%d\nultimo=%s\nanterior=%s\ngrupo=%s\n",
           tvcfg.lista, tvcfg.epg, tvcfg.tmdb, tvcfg.idioma, tvcfg.h12, tvcfg.aspecto, tvcfg.ultimo, tvcfg.anterior, tvcfg.grupo);
  dados_gravar("tv.cfg", b);
  free(b);
}

int tvcfg_idioma(void) { return tvcfg.idioma; }
int tvcfg_relogio_12h(void) { return tvcfg.h12; }

#define TV_FAV_MAX 1000
static char *favs[TV_FAV_MAX];
static int nFavs, favsLidos;

static void favsLer(void) {
  char *t, *p;
  if (favsLidos) return;
  favsLidos = 1;
  t = dados_ler("favoritos.txt");
  if (!t) return;
  for (p = t; *p && nFavs < TV_FAV_MAX;) {
    char *fim = strchr(p, '\n');
    if (fim) *fim = 0;
    if (*p) favs[nFavs++] = strdup(p);
    if (!fim) break;
    p = fim + 1;
  }
  free(t);
}

static void favsGravar(void) {
  size_t cap = 16, u = 0;
  char *b;
  int i;
  for (i = 0; i < nFavs; i++) cap += strlen(favs[i]) + 1;
  b = malloc(cap);
  if (!b) return;
  b[0] = 0;
  for (i = 0; i < nFavs; i++) u += (size_t)snprintf(b + u, cap - u, "%s\n", favs[i]);
  dados_gravar("favoritos.txt", b);
  free(b);
}

int tvcfg_favorito(const char *chave) {
  int i;
  favsLer();
  if (!chave || !*chave) return 0;
  for (i = 0; i < nFavs; i++) if (!strcmp(favs[i], chave)) return 1;
  return 0;
}

int tvcfg_favoritos_n(void) {
  favsLer();
  return nFavs;
}

int tvcfg_favorito_alternar(const char *chave) {
  int i;
  favsLer();
  if (!chave || !*chave) return 0;
  for (i = 0; i < nFavs; i++)
    if (!strcmp(favs[i], chave)) {
      free(favs[i]);
      memmove(&favs[i], &favs[i + 1], sizeof favs[0] * (size_t)(nFavs - i - 1));
      nFavs--;
      favsGravar();
      return 0;
    }
  if (nFavs >= TV_FAV_MAX) return 0;
  favs[nFavs] = strdup(chave);
  if (!favs[nFavs]) return 0;
  nFavs++;
  favsGravar();
  return 1;
}

#define TV_IMG_MAX 2000
static char *imgChave[TV_IMG_MAX];
static int imgModo[TV_IMG_MAX], nImg, imgLidos;

static void imgLer(void) {
  char *t, *p;
  if (imgLidos) return;
  imgLidos = 1;
  t = dados_ler("imagen.txt");
  if (!t) return;
  for (p = t; *p && nImg < TV_IMG_MAX;) {
    char *fim = strchr(p, '\n'), *tab;
    if (fim) *fim = 0;
    tab = strchr(p, '\t');
    if (tab && tab[1]) {
      imgModo[nImg] = atoi(p);
      imgChave[nImg] = strdup(tab + 1);
      if (imgChave[nImg]) nImg++;
    }
    if (!fim) break;
    p = fim + 1;
  }
  free(t);
}

static void imgGravar(void) {
  size_t cap = 16, u = 0;
  char *b;
  int i;
  for (i = 0; i < nImg; i++) cap += strlen(imgChave[i]) + 16;
  b = malloc(cap);
  if (!b) return;
  b[0] = 0;
  for (i = 0; i < nImg; i++) u += (size_t)snprintf(b + u, cap - u, "%d\t%s\n", imgModo[i], imgChave[i]);
  dados_gravar("imagen.txt", b);
  free(b);
}

int tvcfg_imagem(const char *chave) {
  int i;
  imgLer();
  if (chave && *chave)
    for (i = 0; i < nImg; i++) if (!strcmp(imgChave[i], chave)) return imgModo[i];
  return tvcfg.aspecto;
}

void tvcfg_imagem_definir(const char *chave, int modo) {
  int i;
  imgLer();
  if (!chave || !*chave) return;
  for (i = 0; i < nImg; i++)
    if (!strcmp(imgChave[i], chave)) {
      if (imgModo[i] == modo) return;
      imgModo[i] = modo;
      imgGravar();
      return;
    }
  if (nImg >= TV_IMG_MAX) {
    free(imgChave[0]);
    memmove(&imgChave[0], &imgChave[1], sizeof imgChave[0] * (TV_IMG_MAX - 1));
    memmove(&imgModo[0], &imgModo[1], sizeof imgModo[0] * (TV_IMG_MAX - 1));
    nImg--;
  }
  imgChave[nImg] = strdup(chave);
  if (!imgChave[nImg]) return;
  imgModo[nImg++] = modo;
  imgGravar();
}

static int campos(char *linha, char **c, int max) {
  int k = 0;
  c[k++] = linha;
  while (k < max) {
    char *t = strchr(c[k - 1], '\t');
    if (!t) break;
    *t = 0;
    c[k++] = t + 1;
  }
  return k;
}

static void recentesLer(void) {
  char *t, *p;
  if (recentesLidos) return;
  recentesLidos = 1;
  nRecentes = 0;
  t = dados_ler("recientes.txt");
  if (!t) return;
  for (p = t; *p && nRecentes < TV_RECENTES_MAX;) {
    char *fim = strchr(p, '\n'), *c[6];
    int nc;
    if (fim) *fim = 0;
    nc = campos(p, c, 6);
    if (nc >= 5) {
      TvRecente *r = &recentes[nRecentes++];
      r->quando = atoll(c[0]);
      r->fim = nc >= 6 ? atoll(c[5]) : 0;
      snprintf(r->chave, sizeof r->chave, "%s", c[1]);
      snprintf(r->canal, sizeof r->canal, "%s", c[2]);
      snprintf(r->titulo, sizeof r->titulo, "%s", c[3]);
      snprintf(r->icone, sizeof r->icone, "%s", c[4]);
    }
    if (!fim) break;
    p = fim + 1;
  }
  free(t);
}

static void limparTab(char *dst, size_t n, const char *s) {
  size_t i = 0;
  for (; s && *s && i + 1 < n; s++) dst[i++] = (*s == '\t' || *s == '\n' || *s == '\r') ? ' ' : *s;
  dst[i] = 0;
}

static void recentesGravar(void) {
  size_t cap = (size_t)nRecentes * 1400 + 16, u = 0;
  char *b = malloc(cap);
  int i;
  if (!b) return;
  b[0] = 0;
  for (i = 0; i < nRecentes; i++)
    u += (size_t)snprintf(b + u, cap - u, "%lld\t%s\t%s\t%s\t%s\t%lld\n", recentes[i].quando, recentes[i].chave,
                          recentes[i].canal, recentes[i].titulo, recentes[i].icone, recentes[i].fim);
  dados_gravar("recientes.txt", b);
  free(b);
}

int tvcfg_recentes(TvRecente *dst, int max) {
  int i;
  recentesLer();
  for (i = 0; i < nRecentes && i < max; i++) dst[i] = recentes[i];
  return i;
}

void tvcfg_recente_marcar(const char *chave, const char *canal, const char *titulo, const char *icone, long long fim) {
  TvRecente r;
  int i;
  recentesLer();
  if (!chave || !*chave) return;
  memset(&r, 0, sizeof r);
  r.quando = (long long)time(NULL);
  r.fim = fim;
  limparTab(r.chave, sizeof r.chave, chave);
  limparTab(r.canal, sizeof r.canal, canal);
  limparTab(r.titulo, sizeof r.titulo, titulo);
  limparTab(r.icone, sizeof r.icone, icone);
  for (i = 0; i < nRecentes; i++)
    if (!strcmp(recentes[i].chave, r.chave) && !strcmp(recentes[i].titulo, r.titulo)) break;
  if (i == nRecentes && nRecentes == TV_RECENTES_MAX) i = TV_RECENTES_MAX - 1;
  else if (i == nRecentes) nRecentes++;
  memmove(&recentes[1], &recentes[0], sizeof recentes[0] * (size_t)i);
  recentes[0] = r;
  recentesGravar();
}

void tvcfg_recentes_limpar(void) {
  recentesLer();
  nRecentes = 0;
  dados_gravar("recientes.txt", "");
}

static void avisosLer(void) {
  char *t, *p;
  if (avisosLidos) return;
  avisosLidos = 1;
  nAvisos = 0;
  t = dados_ler("avisos.txt");
  if (!t) return;
  for (p = t; *p && nAvisos < TV_AVISOS_MAX;) {
    char *fim = strchr(p, '\n'), *c[6];
    if (fim) *fim = 0;
    if (campos(p, c, 6) == 6) {
      TvAviso *a = &avisos[nAvisos++];
      memset(a, 0, sizeof *a);
      a->ini = atoll(c[0]);
      a->fim = atoll(c[1]);
      a->disparado = atoi(c[2]);
      snprintf(a->chave, sizeof a->chave, "%s", c[3]);
      snprintf(a->canal, sizeof a->canal, "%s", c[4]);
      snprintf(a->titulo, sizeof a->titulo, "%s", c[5]);
    }
    if (!fim) break;
    p = fim + 1;
  }
  free(t);
}

static void avisosGravar(void) {
  size_t cap = (size_t)nAvisos * 800 + 16, u = 0;
  char *b = malloc(cap);
  int i;
  if (!b) return;
  b[0] = 0;
  for (i = 0; i < nAvisos; i++)
    u += (size_t)snprintf(b + u, cap - u, "%lld\t%lld\t%d\t%s\t%s\t%s\n", avisos[i].ini, avisos[i].fim,
                          avisos[i].disparado, avisos[i].chave, avisos[i].canal, avisos[i].titulo);
  dados_gravar("avisos.txt", b);
  free(b);
}

int tvcfg_avisos(TvAviso **lista) {
  avisosLer();
  if (lista) *lista = avisos;
  return nAvisos;
}

int tvcfg_aviso_existe(const char *chave, long long ini) {
  int i;
  avisosLer();
  for (i = 0; i < nAvisos; i++)
    if (avisos[i].ini == ini && !strcmp(avisos[i].chave, chave)) return 1;
  return 0;
}

int tvcfg_aviso_alternar(const char *chave, const char *canal, const char *titulo, long long ini, long long fim) {
  int i;
  avisosLer();
  for (i = 0; i < nAvisos; i++)
    if (avisos[i].ini == ini && !strcmp(avisos[i].chave, chave)) {
      memmove(&avisos[i], &avisos[i + 1], sizeof avisos[0] * (size_t)(nAvisos - i - 1));
      nAvisos--;
      avisosGravar();
      return 0;
    }
  if (nAvisos == TV_AVISOS_MAX) {
    memmove(&avisos[0], &avisos[1], sizeof avisos[0] * (TV_AVISOS_MAX - 1));
    nAvisos--;
  }
  memset(&avisos[nAvisos], 0, sizeof avisos[0]);
  avisos[nAvisos].ini = ini;
  avisos[nAvisos].fim = fim;
  limparTab(avisos[nAvisos].chave, sizeof avisos[0].chave, chave);
  limparTab(avisos[nAvisos].canal, sizeof avisos[0].canal, canal);
  limparTab(avisos[nAvisos].titulo, sizeof avisos[0].titulo, titulo);
  nAvisos++;
  avisosGravar();
  return 1;
}

void tvcfg_aviso_disparado(int i) {
  avisosLer();
  if (i < 0 || i >= nAvisos) return;
  avisos[i].disparado = 1;
  avisosGravar();
}

void tvcfg_avisos_limpar_velhos(long long agora) {
  int i, j = 0, mudou = 0;
  avisosLer();
  for (i = 0; i < nAvisos; i++) {
    long long fim = avisos[i].fim > avisos[i].ini ? avisos[i].fim : avisos[i].ini + 3600;
    if (fim < agora) { mudou = 1; continue; }
    avisos[j++] = avisos[i];
  }
  nAvisos = j;
  if (mudou) avisosGravar();
}
