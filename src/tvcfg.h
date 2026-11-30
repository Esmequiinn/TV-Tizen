#ifndef TV_CFG_H
#define TV_CFG_H

#define TVCFG_URL 2048

typedef struct {
  char lista[TVCFG_URL];
  char epg[TVCFG_URL];
  char tmdb[160];
  int idioma;
  int h12;
  int aspecto;
  char ultimo[256];
  char anterior[256];
  char grupo[200];
} TvCfg;

extern TvCfg tvcfg;

void tvcfg_carregar(void);
void tvcfg_salvar(void);
int tvcfg_idioma(void);
int tvcfg_relogio_12h(void);

#define TV_RECENTES_MAX 24
typedef struct {
  long long quando, fim;
  char chave[256];
  char canal[200];
  char titulo[240];
  char icone[600];
} TvRecente;

int tvcfg_favorito(const char *chave);
int tvcfg_favorito_alternar(const char *chave);
int tvcfg_favoritos_n(void);
int tvcfg_imagem(const char *chave);
void tvcfg_imagem_definir(const char *chave, int modo);

int tvcfg_recentes(TvRecente *dst, int max);
void tvcfg_recente_marcar(const char *chave, const char *canal, const char *titulo, const char *icone, long long fim);
void tvcfg_recentes_limpar(void);

#define TV_AVISOS_MAX 64
typedef struct {
  long long ini, fim;
  char chave[256];
  char canal[200];
  char titulo[240];
  int disparado;
} TvAviso;

int tvcfg_avisos(TvAviso **lista);
int tvcfg_aviso_existe(const char *chave, long long ini);
int tvcfg_aviso_alternar(const char *chave, const char *canal, const char *titulo, long long ini, long long fim);
void tvcfg_aviso_disparado(int i);
void tvcfg_avisos_limpar_velhos(long long agora);

#endif
