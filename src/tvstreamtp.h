#ifndef TV_STREAMTP_H
#define TV_STREAMTP_H

int tvstreamtp_ids(const char *norm, const char *ids[], int max);
int tvstreamtp_es(const char *url);
const char *tvstreamtp_etiqueta(const char *token);
const char *tvstreamtp_cab(const char *token);
const char *tvstreamtp_resolver(const char *token);
const char *tvstreamtp_cacheado(const char *token);
int tvstreamtp_async(const char *token);
void tvstreamtp_invalidar(const char *token);

#endif
