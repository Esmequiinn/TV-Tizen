#ifndef TV_GUIA_H
#define TV_GUIA_H

#include "tvlista.h"

typedef struct {
  long long ini, fim;
  int titulo, sub, desc, cat, icone;
  int canal;
  int futebol;
} TvProg;

typedef struct {
  int id, nome, norm, icone;
  int p0, np;
} TvGCanal;

typedef struct {
  char *arena;
  size_t nArena, capArena;
  TvGCanal *c;
  int nc, capc;
  TvProg *p;
  int np, capp;
  long long quando;
  unsigned sig;
} TvGuia;

#define TG_S(G, off) ((G)->arena + (off))

enum { TVG_PARADO = 0, TVG_LOCAL, TVG_REDE, TVG_ERRO };

void tvguia_iniciar(void);
void tvguia_atualizar(const TvLista *L, int forcar);
int tvguia_bombear(void);
const TvGuia *tvguia(void);
int tvguia_estado(void);
const char *tvguia_erro(void);
long long tvguia_bytes(void);
void tvguia_mapear(const TvLista *L);
int tvguia_prog_em(int epg, long long t);
int tvguia_progs(int epg, int *p0);
const TvProg *tvguia_prog(int i);
const char *tvguia_str(int off);
int tvguia_texto_futebol(const char *titulo, const char *cat, const char *desc);

#endif
