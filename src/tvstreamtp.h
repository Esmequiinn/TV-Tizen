#ifndef TV_STREAMTP_H
#define TV_STREAMTP_H

int tvstreamtp_ids(const char *norm, const char *ids[], int max);
const char *tvstreamtp_cab(void);
const char *tvstreamtp_resolver(const char *id);
void tvstreamtp_invalidar(const char *id);

#endif
