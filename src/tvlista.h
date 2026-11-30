#ifndef TV_LISTA_H
#define TV_LISTA_H

#include <stddef.h>

typedef struct {
  int url, cab;
} TvOpcao;

typedef struct {
  int nome, logo, grupo, tvgid, chave, nomeNorm;
  int op0, nOp;
  int grupoIdx;
  int epg;
} TvCanal;

typedef struct {
  char *arena;
  size_t nArena, capArena;
  TvCanal *canais;
  int nCanais, capCanais;
  TvOpcao *ops;
  int nOps, capOps;
  int *grupos;
  int nGrupos, capGrupos;
  char epgUrls[4096];
  long long quando;
} TvLista;

#define TV_S(L, off) ((L)->arena + (off))

enum { TVL_PARADO = 0, TVL_LOCAL, TVL_REDE, TVL_ERRO };

void tvlista_iniciar(void);
void tvlista_recarregar(int rede);
int tvlista_bombear(void);
const TvLista *tvlista(void);
int tvlista_estado(void);
const char *tvlista_erro(void);
long long tvlista_bytes(void);
int tvlista_canal_por_chave(const char *chave);
void tvlista_normalizar(const char *s, char *dst, size_t n);
const char *tvlista_canal_nome(int i);
const char *tvlista_canal_logo(int i);
const char *tvlista_canal_chave(int i);
const char *tvlista_canal_grupo(int i);
int tvlista_n(void);
void tvlista_definir_epg(int canal, int epg);
void tvlista_url_direta(const char *in, char *out, size_t n);

#endif
