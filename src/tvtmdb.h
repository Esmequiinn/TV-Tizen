#ifndef TV_TMDB_H
#define TV_TMDB_H

void tvtmdb_iniciar(void);
int tvtmdb_arte(const char *titulo, const char **poster, const char **fundo);
void tvtmdb_limpar_titulo(const char *titulo, char *dst, unsigned n);

#endif
