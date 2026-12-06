// PROXY DE TS DA LIVE TV. Ver proxyts.h para o porque.
#include "mediaurl.h"
#include "proxyts.h"
#include <string.h>

int proxyts_candidata(const char *url, int mp4) {
  const char *q;
  size_t n;
  if (!url || mp4) return 0;
  if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) return 0;
  // A extensao do caminho, sem a query: ".../video.mp4?token=..." e arquivo.
  q = strchr(url, '?');
  n = q ? (size_t)(q - url) : strlen(url);
  if (n >= 4 && (!strncmp(url + n - 4, ".mp4", 4) || !strncmp(url + n - 4, ".mkv", 4))) return 0;
  return 1;
}

int proxyts_hls_candidata(const char *url, const char *cabs) {
  const char *q;
  size_t n, i;
  char low[512];
  if (!url || (strncmp(url, "http://", 7) && strncmp(url, "https://", 8))) return 0;
  if (!strncmp(url, "http://127.0.0.1", 16)) return 0;
  q = strchr(url, '?');
  n = q ? (size_t)(q - url) : strlen(url);
  if (n >= sizeof low) n = sizeof low - 1;
  for (i = 0; i < n; i++) low[i] = (char)(url[i] >= 'A' && url[i] <= 'Z' ? url[i] + 32 : url[i]);
  low[n] = 0;
  if (!strstr(low, ".m3u8") && !strstr(low, "/m3u8")) return 0;
  if (strstr(low, "addonlatam") || strstr(low, "/px/")) return 1;
  return cabs && *cabs;
}

#if defined(__EMSCRIPTEN__) || defined(NV_ANDROID)
int  proxyts_url_hls(const char *f, char *s, size_t n) { (void)f; (void)s; (void)n; return 0; }
void proxyts_definir_cabecalhos(const char *c) { (void)c; }
int  proxyts_redirecionou(void) { return 0; }
int  proxyts_disponivel(void) { return 0; }
int  proxyts_url(const char *f, char *s, size_t n) { (void)f; (void)s; (void)n; return 0; }
void proxyts_parar(void) {}
int  proxyts_e_url(const char *u) { (void)u; return 0; }
const char *proxyts_resolver(const char *url, char *buf, size_t n) {
  (void)buf; (void)n;
  if (url && !strncmp(url, PROXYTS_HLS, 6)) return url + 6;
  return url && !strncmp(url, PROXYTS_PREFIXO, 8) ? url + 8 : url;
}
#else

#include "rede.h"
#include "livetv_regras.h"
// Keep the network proxy independent of SDL headers.
extern int ajustes_livetv_resolucao(void);
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0   // Mac: SO_NOSIGPIPE no socket
#endif

#define PX_SEG_MAX      64        // segmentos lidos de uma playlist
#define PX_SEG_TETO     (48L << 20)  // um segmento nunca passa disto
#define PX_PONTA        3         // comeca 3 segmentos antes do fim (como os players)
#define PX_SEM_NOVO_S   40        // sem segmento novo por isto: a fonte morreu
#define PX_FALHAS_MAX   6         // pedidos de playlist seguidos que falharam

static pthread_mutex_t trava = PTHREAD_MUTEX_INITIALIZER;
static int sockOuvir = -1, porta;
static char fonteAtual[NV_MEDIA_URL_MAX];
// Cabecalhos do addon: os pendentes (proxima sessao) e os da sessao em curso.
static char cabsPendentes[512], cabsAtual[512];
static atomic_uint sessaoAtual, sessaoRedirecionada;
static int modoHls;
// O download do segmento em curso, para a troca de canal cortar na hora (a
// conta de 1 tela recusaria o canal novo com o velho ainda baixando).
static volatile int *cancelarEmCurso;

// --- playlist -----------------------------------------------------------------
typedef struct {
  int  alvo;            // EXT-X-TARGETDURATION (s)
  long seq0;            // EXT-X-MEDIA-SEQUENCE
  int  n;
  char uri[PX_SEG_MAX][1024];
  int  mestre;          // e master playlist: uri[0] e a variante escolhida
  int  fim;             // EXT-X-ENDLIST
  // O que o proxy NAO converte (#283): segmento cifrado (EXT-X-KEY com METHOD
  // diferente de NONE) e segmento fMP4 (EXT-X-MAP). Os dois chegariam ao uMS
  // como lixo; o certo e encerrar e deixar o app tentar a fonte direto.
  int  cifrado, fmp4;
} PxLista;

// "Nome: valor" por linha -> vetor terminado em NULL para rede.h (ate 7).
static const char *const *pxVetor(char *copia, const char **v) {
  char *l, *ctx = NULL;
  int k = 0;
  for (l = strtok_r(copia, "\n", &ctx); l && k < 7; l = strtok_r(NULL, "\n", &ctx))
    if (*l) v[k++] = l;
  v[k] = NULL;
  return k ? v : NULL;
}

static void pxJuntar(const char *base, const char *rel, char *dst, size_t n) {
  size_t semQuery = strcspn(base, "?"), barra = 0, i;
  if (!strncmp(rel, "http://", 7) || !strncmp(rel, "https://", 8)) { snprintf(dst, n, "%s", rel); return; }
  if (rel[0] == '/') {
    const char *h = strstr(base, "://"), *b = h ? strchr(h + 3, '/') : NULL;
    snprintf(dst, n, "%.*s%s", b ? (int)(b - base) : (int)strlen(base), base, rel);
    return;
  }
  for (i = 0; i < semQuery; i++) if (base[i] == '/') barra = i;
  snprintf(dst, n, "%.*s/%s", (int)barra, base, rel);
}

// Parse a media/master playlist. Automatic uses the highest variant; an
// explicit resolution uses the nearest height. Re-read settings on each open.
static int pxLer(const char *texto, const char *base, PxLista *l) {
  const char *p = texto;
  int proximaEhVariante = 0, altura = 0, melhorAltura = -1;
  int alvo = nv_res_opcao_altura(ajustes_livetv_resolucao()), melhorDif = 1 << 30;
  long banda = 0, melhorBanda = -1;
  memset(l, 0, sizeof *l);
  l->alvo = 6;
  if (!texto || strncmp(texto, "#EXTM3U", 7)) return 0;
  while (p && *p) {
    size_t k = strcspn(p, "\r\n");
    char linha[1024];
    snprintf(linha, sizeof linha, "%.*s", (int)(k < sizeof linha ? k : sizeof linha - 1), p);
    if (!strncmp(linha, "#EXT-X-TARGETDURATION:", 22)) l->alvo = atoi(linha + 22);
    else if (!strncmp(linha, "#EXT-X-MEDIA-SEQUENCE:", 22)) l->seq0 = atol(linha + 22);
    else if (!strncmp(linha, "#EXT-X-ENDLIST", 14)) l->fim = 1;
    else if (!strncmp(linha, "#EXT-X-KEY:", 11) && !strstr(linha, "METHOD=NONE")) l->cifrado = 1;
    else if (!strncmp(linha, "#EXT-X-MAP:", 11)) l->fmp4 = 1;
    else if (!strncmp(linha, "#EXT-X-STREAM-INF", 17)) {
      const char *r = strstr(linha, "RESOLUTION="), *b = strstr(linha, "BANDWIDTH=");
      int largura;
      altura = 0; banda = b ? atol(b + 10) : 0;
      if (r) sscanf(r + 11, "%dx%d", &largura, &altura);
      proximaEhVariante = 1;
    }
    else if (linha[0] && linha[0] != '#') {
      if (proximaEhVariante) {
        int dif = abs(altura - alvo);
        if (!l->mestre || (alvo ? dif < melhorDif :
            altura > melhorAltura || (altura == melhorAltura && banda > melhorBanda))) {
          melhorAltura = altura; melhorBanda = banda; melhorDif = dif;
          l->mestre = 1; pxJuntar(base, linha, l->uri[0], sizeof l->uri[0]); l->n = 1;
        }
        proximaEhVariante = 0;
      } else if (!l->mestre && l->n < PX_SEG_MAX) {
        pxJuntar(base, linha, l->uri[l->n], sizeof l->uri[0]);
        l->n++;
      }
    }
    p += k;
    while (*p == '\r' || *p == '\n') p++;
  }
  if (l->alvo < 1) l->alvo = 1;
  if (l->alvo > 15) l->alvo = 15;
  return l->n > 0;
}

// --- MPEG-TS ------------------------------------------------------------------
// Guarda o PAT e o PMT do segmento (o ultimo visto) para repor no comeco de um
// segmento que nao comece por eles.
typedef struct { unsigned char pat[188], pmt[188]; int temPat, temPmt, pmtPid; } PxTabelas;

static int pxPid(const unsigned char *k) { return ((k[1] & 0x1F) << 8) | k[2]; }

static void pxColher(const unsigned char *b, long n, PxTabelas *t) {
  long i;
  for (i = 0; i + 188 <= n; i += 188) {
    const unsigned char *k = b + i;
    int pid;
    if (k[0] != 0x47) break;
    pid = pxPid(k);
    if (pid == 0 && (k[1] & 0x40)) {
      int af = (k[3] >> 4) & 3, off = 4 + (af == 3 ? 1 + k[4] : 0), p, sl, j;
      if (off >= 187) continue;
      p = off + 1 + k[off];
      if (p + 12 > 188 || k[p] != 0) continue;
      sl = ((k[p + 1] & 0x0F) << 8) | k[p + 2];
      for (j = p + 8; j + 4 <= p + 3 + sl - 4 && j + 4 <= 188; j += 4)
        if ((k[j] << 8 | k[j + 1]) != 0) { t->pmtPid = ((k[j + 2] & 0x1F) << 8) | k[j + 3]; break; }
      memcpy(t->pat, k, 188); t->temPat = 1;
    } else if (t->pmtPid && pid == t->pmtPid && (k[1] & 0x40)) {
      memcpy(t->pmt, k, 188); t->temPmt = 1;
    }
    if (t->temPat && t->temPmt && i > 188 * 64) break;
  }
}

// Onde comecam os pacotes alinhados (pode haver lixo antes); -1 = nao e TS.
static long pxInicio(const unsigned char *b, long n) {
  long i;
  for (i = 0; i < 188 && i + 376 < n; i++)
    if (b[i] == 0x47 && b[i + 188] == 0x47 && b[i + 376] == 0x47) return i;
  return -1;
}

// --- envio ----------------------------------------------------------------------
static int pxEnviar(int s, const void *b, size_t n) {
  const char *p = b;
  while (n) {
    ssize_t r = send(s, p, n, MSG_NOSIGNAL);
    if (r < 0 && errno == EINTR) continue;
    if (r <= 0) return 0;
    p += r; n -= (size_t)r;
  }
  return 1;
}

typedef struct PxFluxo PxFluxo;
typedef struct PxConexao {
  int s; unsigned sessao; char fonte[NV_MEDIA_URL_MAX]; volatile int cancelar;
  PxFluxo *fluxo;
  struct PxConexao *proxima;
  uint64_t pos;
  int proteger;                    // cursor entregue, protegido por fluxo->trava
  int head;
} PxConexao;

// O uMS faz mais de um GET durante o mesmo load (sonda e leitura). Uma
// segunda conexao nao pode fechar a primeira: isso virava endOfStream depois
// de 10..20s na C4. Uma ingestao HLS alimenta todos os leitores locais.
#define PX_BUFFER ((16U << 20) / 188 * 188)
#define PX_BLOCO (188U * 256)
struct PxFluxo {
  pthread_mutex_t trava;
  pthread_cond_t chegou;
  unsigned char *buffer;
  uint64_t inicio, fim;
  uint64_t segmentos[64];
  unsigned nSegmentos;
  PxTabelas tabelas;
  unsigned refs;                    // protegido pela trava global
  int encerrado, leitores;
  PxConexao *clientes;
  time_t semLeitorDesde;
  char lista[4096];
  char cabs[512];                   // os do addon, para playlist e segmentos
  PxConexao produtor;
};
static PxFluxo *fluxoAtual;
static uint64_t pxCursorInicio(const PxFluxo *f);

static void pxFluxoDestruir(PxFluxo *f) {
  pthread_cond_destroy(&f->chegou);
  pthread_mutex_destroy(&f->trava);
  free(f->buffer); free(f);
}

static void pxFluxoSoltar(PxFluxo *f) {
  int destruir;
  pthread_mutex_lock(&trava);
  destruir = --f->refs == 0;
  pthread_mutex_unlock(&trava);
  if (destruir) pxFluxoDestruir(f);
}

// Chamado com trava global; produtor/leitores conservam suas referencias.
static void pxFluxoParar(void) {
  PxFluxo *f = fluxoAtual;
  if (!f) return;
  fluxoAtual = NULL;
  __atomic_store_n(&f->produtor.cancelar, 1, __ATOMIC_RELEASE);
  pthread_mutex_lock(&f->trava);
  f->encerrado = 1; pthread_cond_broadcast(&f->chegou);
  pthread_mutex_unlock(&f->trava);
  if (--f->refs == 0) pxFluxoDestruir(f);
}

static int pxViva(const PxConexao *c) {
  if (__atomic_load_n(&c->cancelar, __ATOMIC_ACQUIRE) || atomic_load(&sessaoAtual) != c->sessao) return 0;
  if (c->s < 0 && c->fluxo) {
    int ocioso;
    pthread_mutex_lock(&c->fluxo->trava);
    ocioso = c->fluxo->semLeitorDesde && time(NULL) - c->fluxo->semLeitorDesde >= 3;
    pthread_mutex_unlock(&c->fluxo->trava);
    if (ocioso) return 0;
  }
  return 1;
}

static void pxDormir(const PxConexao *c, int ms) {
  while (ms > 0 && pxViva(c)) { usleep(100 * 1000); ms -= 100; }
}

// A playlist (de midia) ao vivo, com a variante resolvida. `final` recebe o
// endereco depois dos redirecionamentos — e a base dos segmentos.
//
// COM CABECALHOS DO ADDON (#283) o pedido sai por rede_baixar_bin_medido_
// controle, que os aceita mas nao diz o endereco final: a base dos segmentos
// e o endereco pedido. O redirecionamento da FONTE ja foi resolvido uma vez em
// pxAtender (rede_url_final_cab), e e esse endereco que chega aqui.
static int pxPlaylist(const char *url, const char *cabs, PxLista *l, char *final, size_t nf) {
  char atual[NV_MEDIA_URL_MAX];
  int volta;
  snprintf(atual, sizeof atual, "%s", url);
  for (volta = 0; volta < 3; volta++) {
    long n = 0;
    int st = 0, er = 0;
    char fin[NV_MEDIA_URL_MAX];
    char *b;
    fin[0] = 0;
    if (cabs && *cabs) {
      char copia[512];
      const char *v[8];
      RedeMedida md;
      RedeControle ctl;
      memset(&md, 0, sizeof md);
      ctl.max_bytes = 1048576; ctl.cancelado = NULL;
      snprintf(copia, sizeof copia, "%s", cabs);
      b = rede_baixar_bin_medido_controle(atual, 8, pxVetor(copia, v), &ctl, &n, &md);
      if (b && (md.status < 200 || md.status >= 300)) { free(b); b = NULL; }
    } else
      b = rede_baixar_trecho_st(atual, 8, 0, 1048575, &n, &st, &er, fin, sizeof fin);
    if (!b || n <= 0) { free(b); return 0; }
    if (fin[0]) snprintf(atual, sizeof atual, "%s", fin);
    if (!pxLer(b, atual, l)) { free(b); return 0; }
    free(b);
    if (!l->mestre) { snprintf(final, nf, "%s", atual); return 1; }
    snprintf(atual, sizeof atual, "%s", l->uri[0]);
  }
  return 0;
}

static void pxInicioSegmento(PxFluxo *f) {
  pthread_mutex_lock(&f->trava);
  f->segmentos[f->nSegmentos++ % 64] = f->fim;
  pthread_mutex_unlock(&f->trava);
}

static int pxEntregar(PxConexao *c, const void *b, size_t n) {
  PxFluxo *f = c->fluxo;
  const unsigned char *p = b;
  while (n) {
    size_t guardar = n < PX_BLOCO ? n : PX_BLOCO, off, primeira;
    uint64_t limite;
    struct timespec prazo;
    pthread_mutex_lock(&f->trava);
    limite = f->fim + guardar > PX_BUFFER ? f->fim + guardar - PX_BUFFER : 0;
    clock_gettime(CLOCK_REALTIME, &prazo); prazo.tv_nsec += 250000000;
    if (prazo.tv_nsec >= 1000000000) { prazo.tv_nsec -= 1000000000; prazo.tv_sec++; }
    for (;;) {
      uint64_t maisAdiantado = 0;
      int ativos = 0, r;
      PxConexao *leitor;
      for (leitor = f->clientes; leitor; leitor = leitor->proxima)
        if (leitor->proteger) {
          ativos++;
          if (leitor->pos > maisAdiantado) maisAdiantado = leitor->pos;
        }
      if (!ativos || maisAdiantado >= limite || f->encerrado) break;
      // Destravar permite ao leitor ativo consumir o comeco de um segmento
      // maior que o ring. Uma sonda parada nao prende o fluxo indefinidamente.
      r = pthread_cond_timedwait(&f->chegou, &f->trava, &prazo);
      if (r == ETIMEDOUT) {
        for (leitor = f->clientes; leitor; leitor = leitor->proxima)
          if (leitor->pos < limite) leitor->proteger = 0;
        break;
      }
    }
    if (f->encerrado) { pthread_mutex_unlock(&f->trava); return 0; }
    off = (size_t)(f->fim % PX_BUFFER);
    primeira = guardar < PX_BUFFER - off ? guardar : PX_BUFFER - off;
    memcpy(f->buffer + off, p, primeira);
    memcpy(f->buffer, p + primeira, guardar - primeira);
    f->fim += guardar;
    if (f->fim - f->inicio > PX_BUFFER) f->inicio = f->fim - PX_BUFFER;
    pthread_cond_broadcast(&f->chegou);
    pthread_mutex_unlock(&f->trava);
    p += guardar; n -= guardar;
  }
  return 1;
}

static void pxHls(PxConexao *c, const char *urlLista, const char *cabs) {
  PxLista *lp = malloc(sizeof *lp);
  PxTabelas tab;
  char base[NV_MEDIA_URL_MAX];
  long ultimo = -1, segs = 0, bytes = 0;
  int falhas = 0;
  time_t desdeNovo = time(NULL), t0 = time(NULL);
  memset(&tab, 0, sizeof tab);
  if (!lp) return;
#define l (*lp)
  while (pxViva(c)) {
    int i, novos = 0;
    if (!pxPlaylist(urlLista, cabs, &l, base, sizeof base)) {
      if (++falhas >= PX_FALHAS_MAX) { printf("[proxy-ts] playlist falhou %d vezes: fim\n", falhas); break; }
      pxDormir(c, 1000);
      continue;
    }
    falhas = 0;
    if (l.cifrado || l.fmp4) {
      printf("[proxy-ts] HLS %s: o proxy nao converte, fim (o app tenta a fonte direto)\n",
             l.cifrado ? "cifrado (EXT-X-KEY)" : "fMP4 (EXT-X-MAP)");
      fflush(stdout);
      break;
    }
    // A PRIMEIRA LEITURA comeca perto da ponta; playlist que voltou atras
    // (painel reiniciou o canal) recomeca da ponta tambem.
    if (ultimo < 0 || l.seq0 + l.n - 1 < ultimo) {
      long ini = l.seq0 + (l.n > PX_PONTA ? l.n - PX_PONTA : 0);
      if (ultimo >= 0) printf("[proxy-ts] a playlist voltou (seq %ld < %ld): recomecando da ponta\n",
                              l.seq0 + l.n - 1, ultimo);
      else printf("[proxy-ts] HLS: %d segmento(s), alvo %d s, comecando no %ld\n", l.n, l.alvo,
                  ini - l.seq0);
      fflush(stdout);
      ultimo = ini - 1;
    }
    for (i = 0; i < l.n && pxViva(c); i++) {
      long seq = l.seq0 + i, n = 0, ini;
      RedeMedida md;
      RedeControle ctl;
      unsigned char *b;
      if (seq <= ultimo) continue;
      memset(&md, 0, sizeof md);
      ctl.max_bytes = PX_SEG_TETO;
      ctl.cancelado = &c->cancelar;
      pthread_mutex_lock(&trava); cancelarEmCurso = &c->cancelar; pthread_mutex_unlock(&trava);
      { char copia[512];
        const char *v[8];
        snprintf(copia, sizeof copia, "%s", cabs ? cabs : "");
        b = (unsigned char *)rede_baixar_bin_medido_controle(l.uri[i], 15, pxVetor(copia, v), &ctl,
                                                             &n, &md); }
      pthread_mutex_lock(&trava); if (cancelarEmCurso == &c->cancelar) cancelarEmCurso = NULL; pthread_mutex_unlock(&trava);
      if (!pxViva(c)) { free(b); break; }
      ultimo = seq;
      if (!b || n < 188 || (ini = pxInicio(b, n)) < 0) {
        printf("[proxy-ts] segmento %ld sem TS (HTTP %d, %ld B): pulado\n", seq, md.status, n);
        fflush(stdout);
        free(b);
        continue;
      }
      // PAT/PMT ANTES DO PRIMEIRO PACOTE do segmento (o "203 AV Type Not
      // Founded" do segmento unico na C9): se o segmento nao abre com o PAT,
      // repoe o ultimo PAT/PMT visto antes dele.
      pxColher(b + ini, n - ini, &tab);
      pthread_mutex_lock(&c->fluxo->trava);
      c->fluxo->tabelas = tab;
      pthread_mutex_unlock(&c->fluxo->trava);
      pxInicioSegmento(c->fluxo);
      if (pxPid(b + ini) != 0 && tab.temPat && tab.temPmt) {
        if (!pxEntregar(c, tab.pat, 188) || !pxEntregar(c, tab.pmt, 188)) { free(b); goto fim; }
      }
      if (!pxEntregar(c, b + ini, (size_t)((n - ini) / 188 * 188))) { free(b); goto fim; }
      segs++; bytes += n - ini; novos++;
      if (segs <= 3 || segs % 30 == 0) {
        printf("[proxy-ts] segmento %ld: %ld KB em %lu ms (%s)\n", segs, (n - ini) / 1024, md.ms,
               pxPid(b + ini) == 0 ? "abre com PAT" : tab.temPat ? "PAT/PMT reposto" : "sem PAT");
        fflush(stdout);
      }
      free(b);
      desdeNovo = time(NULL);
    }
    if (l.fim) { printf("[proxy-ts] playlist com ENDLIST: fim\n"); break; }
    if (!novos && time(NULL) - desdeNovo > PX_SEM_NOVO_S) {
      printf("[proxy-ts] %d s sem segmento novo: fim\n", PX_SEM_NOVO_S);
      break;
    }
    // REFRESH: metade do alvo quando nada veio (o segmento seguinte esta para
    // sair), o alvo inteiro depois de entregar.
    pxDormir(c, (novos ? l.alvo * 1000 : l.alvo * 500));
  }
fim:
#undef l
  free(lp);
  printf("[proxy-ts] sessao %u encerrada: %ld segmento(s), %ld KB em %ld s\n", c->sessao, segs,
         bytes / 1024, (long)(time(NULL) - t0));
  fflush(stdout);
}

static void *pxProduzir(void *u) {
  PxFluxo *f = u;
  pxHls(&f->produtor, f->lista, f->cabs);
  pthread_mutex_lock(&f->trava);
  f->encerrado = 1; pthread_cond_broadcast(&f->chegou);
  pthread_mutex_unlock(&f->trava);
  pxFluxoSoltar(f);
  return NULL;
}

static PxFluxo *pxFluxoPegar(PxConexao *c, const char *lista, const char *cabs) {
  PxFluxo *f;
  pthread_t t;
  pthread_mutex_lock(&trava);
  if (!pxViva(c)) { pthread_mutex_unlock(&trava); return NULL; }
  f = fluxoAtual;
  if (f) {
    int encerrado;
    pthread_mutex_lock(&f->trava); encerrado = f->encerrado; pthread_mutex_unlock(&f->trava);
    if (encerrado) { pxFluxoParar(); f = NULL; }
  }
  if (!f && lista) {
    f = calloc(1, sizeof *f);
    if (f) f->buffer = malloc(PX_BUFFER);
    if (!f || !f->buffer) { if (f) free(f); pthread_mutex_unlock(&trava); return NULL; }
    if (pthread_mutex_init(&f->trava, NULL) != 0) {
      free(f->buffer); free(f); pthread_mutex_unlock(&trava); return NULL;
    }
    if (pthread_cond_init(&f->chegou, NULL) != 0) {
      pthread_mutex_destroy(&f->trava); free(f->buffer); free(f);
      pthread_mutex_unlock(&trava); return NULL;
    }
    f->refs = 2; // sessao e produtor
    f->produtor.s = -1; f->produtor.sessao = c->sessao; f->produtor.fluxo = f;
    snprintf(f->lista, sizeof f->lista, "%s", lista);
    snprintf(f->cabs, sizeof f->cabs, "%s", cabs ? cabs : "");
    fluxoAtual = f;
    if (pthread_create(&t, NULL, pxProduzir, f) != 0) {
      fluxoAtual = NULL; pxFluxoDestruir(f); pthread_mutex_unlock(&trava); return NULL;
    }
    pthread_detach(t);
  }
  if (f) {
    f->refs++;
    pthread_mutex_lock(&f->trava);
    f->leitores++; f->semLeitorDesde = 0;
    c->pos = pxCursorInicio(f); c->proteger = 1;
    c->proxima = f->clientes; f->clientes = c;
    pthread_mutex_unlock(&f->trava);
  }
  pthread_mutex_unlock(&trava);
  return f;
}

static uint64_t pxCursorInicio(const PxFluxo *f) {
  uint64_t ini = f->fim, um = f->fim, dois = f->fim;
  unsigned n = f->nSegmentos < 64 ? f->nSegmentos : 64;
  for (unsigned i = 0; i < n; i++) {
    uint64_t s = f->segmentos[i];
    if (s < f->inicio || s >= f->fim) continue;
    if (um == f->fim || s > um) { dois = um; um = s; }
    else if (dois == f->fim || s > dois) dois = s;
  }
  ini = dois != f->fim ? dois : um;
  // Um segmento pode exceder o buffer. Ainda ha TS alinhado disponivel;
  // o leitor repoe PAT/PMT e o decoder reencontra o proximo quadro chave.
  return ini == f->fim ? f->inicio : ini;
}

static void pxServirFluxo(PxConexao *c) {
  const char cab[] = "HTTP/1.1 200 OK\r\nContent-Type: video/mp2t\r\n"
    "Cache-Control: no-cache\r\nConnection: close\r\n\r\n";
  PxFluxo *f = c->fluxo;
  unsigned char *b = malloc(PX_BLOCO);
  uint64_t pos;
  int reporTabelas = 1;
  if (c->s < 0) { free(b); return; }
  if (!b || !pxEnviar(c->s, cab, sizeof cab - 1)) { free(b); return; }
  pthread_mutex_lock(&f->trava); pos = c->pos; pthread_mutex_unlock(&f->trava);
  while (pxViva(c)) {
    size_t n, off, primeira;
    PxTabelas tab = {0};
    pthread_mutex_lock(&f->trava);
    if (pos >= f->fim && !f->encerrado) {
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts); ts.tv_sec++;
      pthread_cond_timedwait(&f->chegou, &f->trava, &ts);
    }
    if (pos < f->inicio) { pos = pxCursorInicio(f); reporTabelas = 1; }
    if (pos >= f->fim) {
      int fim = f->encerrado;
      unsigned char byte;
      ssize_t r;
      pthread_mutex_unlock(&f->trava);
      if (fim) break;
      // Detecta a sonda fechada mesmo sem segmento novo, sem conservar um
      // leitor fantasma e a ingestao apos o uMS sair.
      r = recv(c->s, &byte, 1, MSG_PEEK | MSG_DONTWAIT);
      if (r == 0 || (r < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) break;
      continue;
    }
    n = f->fim - pos > PX_BLOCO ? PX_BLOCO : (size_t)(f->fim - pos);
    off = (size_t)(pos % PX_BUFFER);
    primeira = n < PX_BUFFER - off ? n : PX_BUFFER - off;
    memcpy(b, f->buffer + off, primeira);
    memcpy(b + primeira, f->buffer, n - primeira);
    if (reporTabelas) { tab = f->tabelas; reporTabelas = 0; }
    pos += n;
    pthread_mutex_unlock(&f->trava);
    if (tab.temPat && tab.temPmt &&
        (!pxEnviar(c->s, tab.pat, 188) || !pxEnviar(c->s, tab.pmt, 188))) break;
    if (!pxEnviar(c->s, b, n)) break;
    pthread_mutex_lock(&f->trava);
    c->pos = pos; c->proteger = 1;
    pthread_cond_broadcast(&f->chegou);
    pthread_mutex_unlock(&f->trava);
  }
  free(b);
}


static int pxHex(int c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}
static void pxCodificar(const char *s, char *d, size_t n) {
  static const char H[] = "0123456789ABCDEF";
  size_t k = 0;
  for (; *s && k + 4 < n; s++) {
    unsigned char c = (unsigned char)*s;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') d[k++] = (char)c;
    else { d[k++] = '%'; d[k++] = H[c >> 4]; d[k++] = H[c & 15]; }
  }
  d[k] = 0;
}
static void pxDecodificar(const char *s, char *d, size_t n) {
  size_t k = 0;
  while (*s && *s != ' ' && *s != '&' && *s != '\r' && *s != '\n' && k + 1 < n) {
    if (*s == '%' && pxHex(s[1]) >= 0 && pxHex(s[2]) >= 0) { d[k++] = (char)(pxHex(s[1]) * 16 + pxHex(s[2])); s += 3; }
    else d[k++] = *s++;
  }
  d[k] = 0;
}
typedef struct { char *b; size_t n, cap, teto; } PxAcum;
static int pxAcumular(void *o, const char *d, size_t n) {
  PxAcum *a = o;
  if (a->n + n > a->teto) return 0;
  if (a->n + n + 1 > a->cap) {
    size_t cap = a->cap ? a->cap : 262144;
    char *nb;
    while (cap < a->n + n + 1) cap *= 2;
    nb = realloc(a->b, cap);
    if (!nb) return 0;
    a->b = nb; a->cap = cap;
  }
  memcpy(a->b + a->n, d, n);
  a->n += n;
  a->b[a->n] = 0;
  return 1;
}
static char *pxBaixarTudo(const char *url, const char *cabs, size_t teto, size_t *n, char *fin) {
  PxAcum a;
  int64_t total = 0, bytes = 0;
  int st = 0, cross = 0, r;
  memset(&a, 0, sizeof a);
  a.teto = teto;
  fin[0] = 0;
  r = rede_fluxo64(url, cabs && *cabs ? cabs : NULL, 0, pxAcumular, &a, &total, &st, NULL, fin, &cross, 20000, &bytes);
  if (r != 0 || st < 200 || st >= 300 || !a.b) { free(a.b); return NULL; }
  *n = a.n;
  return a.b;
}
static void pxResponder(PxConexao *c, const char *tipo, const void *b, size_t n) {
  char cab[256];
  snprintf(cab, sizeof cab, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lu\r\nAccept-Ranges: none\r\nConnection: close\r\n\r\n", tipo, (unsigned long)n);
  if (pxEnviar(c->s, cab, strlen(cab)) && n && !c->head) pxEnviar(c->s, b, n);
}
static void pxRecusar(int s) {
  static const char nao[] = "HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
  pxEnviar(s, nao, sizeof nao - 1);
}
static int pxSaidaPor(char **o, size_t *n, size_t *cap, const char *t, size_t k) {
  if (*n + k + 2 > *cap) {
    size_t c = *cap ? *cap * 2 : 65536;
    char *nb;
    while (c < *n + k + 2) c *= 2;
    nb = realloc(*o, c);
    if (!nb) return 0;
    *o = nb; *cap = c;
  }
  memcpy(*o + *n, t, k);
  *n += k;
  (*o)[*n] = 0;
  return 1;
}
static void pxHlsLocal(unsigned s, const char *rota, const char *abs, char *dst, size_t n) {
  char *enc = malloc(NV_MEDIA_URL_MAX * 3);
  if (!enc) { snprintf(dst, n, "%s", abs); return; }
  pxCodificar(abs, enc, NV_MEDIA_URL_MAX * 3);
  snprintf(dst, n, "http://127.0.0.1:%d/%s?s=%u&u=%s", porta, rota, s, enc);
  free(enc);
}
static long pxInicioLonge(const unsigned char *b, size_t n);
static unsigned segSessao;
static int segProxy;
static int pxSegDisfarcado(const char *url) {
  long n = 0;
  int st = 0, er = 0, r = 1;
  char fin[NV_MEDIA_URL_MAX];
  unsigned char *b = (unsigned char *)rede_baixar_trecho_st(url, 8, 0, 4095, &n, &st, &er, fin, sizeof fin);
  if (b && n > 8 && (!st || (st >= 200 && st < 300))) {
    long off = pxInicioLonge(b, (size_t)n);
    if (off == 0) r = 0;
    else if (off > 0) r = 1;
    else r = (b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') ||
             (b[0] == 0xFF && b[1] == 0xD8) || !memcmp(b, "GIF8", 4) || !memcmp(b, "BM", 2);
  }
  free(b);
  return r;
}
static int pxSegmentosPeloApp(unsigned sessao, const char *primeiro, const char *cabs) {
  int r;
  if (cabs && *cabs) return 1;
  pthread_mutex_lock(&trava);
  r = segSessao == sessao ? segProxy : -1;
  pthread_mutex_unlock(&trava);
  if (r >= 0) return r;
  r = pxSegDisfarcado(primeiro);
  pthread_mutex_lock(&trava);
  segSessao = sessao; segProxy = r;
  pthread_mutex_unlock(&trava);
  printf("[proxy-hls] sessao %u: pedazos %s\n", sessao, r ? "por el app (disfrazados)" : "directos");
  fflush(stdout);
  return r;
}
static void pxHlsSegmento(PxConexao *c, const char *url, const char *cabs);
static void pxHlsLista(PxConexao *c, const char *url, const char *cabs) {
  size_t n = 0, on = 0, ocap = 0;
  char *fin = malloc(8192), *b, *o = NULL, *linha = malloc(NV_MEDIA_URL_MAX), *abs = malloc(NV_MEDIA_URL_MAX), *loc = malloc(NV_MEDIA_URL_MAX * 3 + 128);
  const char *p, *base;
  int variante = 0, direto = 0;
  if (!fin || !linha || !abs || !loc) { pxRecusar(c->s); goto fim; }
  b = pxBaixarTudo(url, cabs, 4u << 20, &n, fin);
  if (b && n >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) {
    memmove(b, b + 3, n - 3 + 1);
    n -= 3;
  }
  if (!b || n < 7 || strncmp(b, "#EXTM3U", 7)) {
    printf("[proxy-hls] sessao %u: no es lista (%lu B), se manda como pedazo\n", c->sessao, (unsigned long)n);
    fflush(stdout);
    free(b);
    pxHlsSegmento(c, url, cabs);
    goto fim;
  }
  base = fin[0] ? fin : url;
  { const char *q = b;
    int var = 0;
    while (*q) {
      size_t k = strcspn(q, "\r\n");
      if (!strncmp(q, "#EXT-X-STREAM-INF", 17)) var = 1;
      else if (k && q[0] != '#') {
        snprintf(linha, NV_MEDIA_URL_MAX, "%.*s", (int)(k < NV_MEDIA_URL_MAX ? k : NV_MEDIA_URL_MAX - 1), q);
        pxJuntar(base, linha, abs, NV_MEDIA_URL_MAX);
        if (!var) direto = !pxSegmentosPeloApp(c->sessao, abs, cabs);
        break;
      }
      q += k;
      while (*q == '\r' || *q == '\n') q++;
    } }
  for (p = b; *p; ) {
    size_t k = strcspn(p, "\r\n");
    snprintf(linha, NV_MEDIA_URL_MAX, "%.*s", (int)(k < NV_MEDIA_URL_MAX ? k : NV_MEDIA_URL_MAX - 1), p);
    if (linha[0] == '#') {
      char *u = strstr(linha, "URI=\"");
      if (!strncmp(linha, "#EXT-X-STREAM-INF", 17)) variante = 1;
      if (u) {
        char *f = strchr(u + 5, '"');
        if (f) {
          *f = 0;
          pxJuntar(base, u + 5, abs, NV_MEDIA_URL_MAX);
          if (!strncmp(linha, "#EXT-X-MEDIA:", 13) || !strncmp(linha, "#EXT-X-I-FRAME-STREAM-INF", 25)) pxHlsLocal(c->sessao, "h.m3u8", abs, loc, NV_MEDIA_URL_MAX * 3 + 128);
          else snprintf(loc, NV_MEDIA_URL_MAX * 3 + 128, "%s", abs);
          pxSaidaPor(&o, &on, &ocap, linha, (size_t)(u + 5 - linha));
          pxSaidaPor(&o, &on, &ocap, loc, strlen(loc));
          pxSaidaPor(&o, &on, &ocap, "\"", 1);
          pxSaidaPor(&o, &on, &ocap, f + 1, strlen(f + 1));
        } else pxSaidaPor(&o, &on, &ocap, linha, strlen(linha));
      } else pxSaidaPor(&o, &on, &ocap, linha, strlen(linha));
      pxSaidaPor(&o, &on, &ocap, "\n", 1);
    } else if (linha[0]) {
      pxJuntar(base, linha, abs, NV_MEDIA_URL_MAX);
      if (!variante && direto) snprintf(loc, NV_MEDIA_URL_MAX * 3 + 128, "%s", abs);
      else pxHlsLocal(c->sessao, variante ? "h.m3u8" : "s.ts", abs, loc, NV_MEDIA_URL_MAX * 3 + 128);
      variante = 0;
      pxSaidaPor(&o, &on, &ocap, loc, strlen(loc));
      pxSaidaPor(&o, &on, &ocap, "\n", 1);
    }
    p += k;
    while (*p == '\r' || *p == '\n') p++;
  }
  free(b);
  if (!o) { pxRecusar(c->s); goto fim; }
  pxResponder(c, "application/vnd.apple.mpegurl", o, on);
  free(o);
fim:
  free(fin); free(linha); free(abs); free(loc);
}
static long pxInicioLonge(const unsigned char *b, size_t n) {
  size_t i, lim = n < 65536 ? n : 65536;
  for (i = 0; i < lim; i++) {
    if (b[i] != 0x47) continue;
    if (i + 376 < n) { if (b[i + 188] == 0x47 && b[i + 376] == 0x47) return (long)i; }
    else if (i + 188 < n) { if (b[i + 188] == 0x47) return (long)i; }
    else if (n - i == 188) return (long)i;
  }
  return -1;
}
typedef struct {
  PxConexao *c;
  unsigned char *pre;
  size_t npre;
  int enviado;
  int64_t total;
} PxSeg;
static long pxInicioFirme(const unsigned char *b, size_t n) {
  size_t i, lim = n < 65536 ? n : 65536;
  for (i = 0; i + 376 < n && i < lim; i++)
    if (b[i] == 0x47 && b[i + 188] == 0x47 && b[i + 376] == 0x47) return (long)i;
  return -1;
}
static int pxSegCabecalho(PxSeg *g, const char *tipo, long off) {
  char cab[256];
  if (g->total > 0 && g->total > off)
    snprintf(cab, sizeof cab, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n",
             tipo, (long long)(g->total - off));
  else snprintf(cab, sizeof cab, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nConnection: close\r\n\r\n", tipo);
  g->enviado = 1;
  if (off > 0) {
    static unsigned avisado;
    if (avisado != g->c->sessao) {
      avisado = g->c->sessao;
      printf("[proxy-hls] sessao %u: segmento disfarcado, %ld B removidos\n", g->c->sessao, off);
      fflush(stdout);
    }
  }
  if (!pxEnviar(g->c->s, cab, strlen(cab))) return 0;
  if (g->c->head) return 0;
  return g->npre > (size_t)off ? pxEnviar(g->c->s, g->pre + off, g->npre - (size_t)off) : 1;
}
static int pxSegRecebe(void *o, const char *d, size_t n) {
  PxSeg *g = o;
  long off;
  if (g->enviado) return pxEnviar(g->c->s, d, n);
  if (g->npre + n > 65536 + 4096) {
    size_t cabe = 65536 + 4096 - g->npre;
    memcpy(g->pre + g->npre, d, cabe);
    g->npre += cabe;
    off = pxInicioFirme(g->pre, g->npre);
    if (!pxSegCabecalho(g, off >= 0 ? "video/mp2t" : "application/octet-stream", off >= 0 ? off : 0)) return 0;
    return pxEnviar(g->c->s, d + cabe, n - cabe);
  }
  memcpy(g->pre + g->npre, d, n);
  g->npre += n;
  off = pxInicioFirme(g->pre, g->npre);
  if (off >= 0) return pxSegCabecalho(g, "video/mp2t", off);
  return 1;
}
static void pxHlsSegmento(PxConexao *c, const char *url, const char *cabs) {
  PxSeg g;
  int64_t bytes = 0;
  int st = 0, cross = 0, r;
  char *fin = malloc(8192);
  memset(&g, 0, sizeof g);
  g.c = c;
  g.pre = malloc(65536 + 4096);
  if (!fin || !g.pre) { free(fin); free(g.pre); pxRecusar(c->s); return; }
  r = rede_fluxo64(url, cabs && *cabs ? cabs : NULL, 0, pxSegRecebe, &g, &g.total, &st, NULL, fin, &cross, 20000, &bytes);
  if (!g.enviado) {
    if ((r == 0 || r == 1) && st >= 200 && st < 300 && g.npre) {
      long off = pxInicioLonge(g.pre, g.npre);
      g.total = (int64_t)g.npre;
      pxSegCabecalho(&g, off >= 0 ? "video/mp2t" : "application/octet-stream", off >= 0 ? off : 0);
    } else {
      printf("[proxy-hls] sessao %u: segmento falhou (HTTP %d)\n", c->sessao, st);
      fflush(stdout);
      pxRecusar(c->s);
    }
  } else if (r < 0) {
    printf("[proxy-hls] sessao %u: segmento cortado (HTTP %d, %lld B)\n", c->sessao, st, (long long)bytes);
    fflush(stdout);
  }
  free(fin);
  free(g.pre);
}

static void *pxAtender(void *u) {
  PxConexao *c = u;
  char req[4096], cab[512], cabs[512];
  ssize_t r, tot = 0;
  unsigned s = 0;
  const char *q;
  // O PEDIDO: so a primeira linha interessa (GET /live.ts?s=N).
  while (tot < (ssize_t)sizeof req - 1) {
    r = recv(c->s, req + tot, sizeof req - 1 - (size_t)tot, 0);
    if (r <= 0) break;
    tot += r; req[tot] = 0;
    if (strstr(req, "\r\n\r\n") || strstr(req, "\n\n")) break;
  }
  req[tot > 0 ? tot : 0] = 0;
  q = strstr(req, "?s=");
  if (q) s = (unsigned)strtoul(q + 3, NULL, 10);
  pthread_mutex_lock(&trava);
  if (s && s == atomic_load(&sessaoAtual)) snprintf(c->fonte, sizeof c->fonte, "%s", fonteAtual);
  else c->fonte[0] = 0;
  snprintf(cabs, sizeof cabs, "%s", c->fonte[0] ? cabsAtual : "");
  { int hls = modoHls;
    pthread_mutex_unlock(&trava);
    c->sessao = s;
    int ini = !strncmp(req, "GET /", 5) ? 5 : !strncmp(req, "HEAD /", 6) ? 6 : 0;
    c->head = ini == 6;
    if (hls && c->fonte[0] && ini &&
        (!strncmp(req + ini, "h.m3u8", 6) || !strncmp(req + ini, "s.ts", 4))) {
      char *u = malloc(NV_MEDIA_URL_MAX);
      const char *fimLinha = strpbrk(req, "\r\n"), *qu = strstr(req, "&u=");
      if (u) {
        if (qu && (!fimLinha || qu < fimLinha)) pxDecodificar(qu + 3, u, NV_MEDIA_URL_MAX);
        else snprintf(u, NV_MEDIA_URL_MAX, "%s", c->fonte);
        if (!strncmp(req + ini, "s.ts", 4)) pxHlsSegmento(c, u, cabs);
        else pxHlsLista(c, u, cabs);
        free(u);
      } else pxRecusar(c->s);
      goto sair;
    }
  }
  if (!c->fonte[0] || strncmp(req, "GET ", 4)) {
    static const char nao[] = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    pxEnviar(c->s, nao, sizeof nao - 1);
    goto sair;
  }
  { const char *p = req, *range = "absent";
    while ((p = strchr(p, '\n')) != NULL) {
      p++;
      if (!strncasecmp(p, "Range:", 6)) {
        const char *v = p + 6;
        while (*v == ' ' || *v == '\t') v++;
        range = !strncmp(v, "bytes=0-", 8) ? "inicio" : "outro";
        break;
      }
    }
    // A URI e os demais cabecalhos podem conter credenciais. Somente a
    // categoria do Range ajuda a confirmar as sondas do uMS no aparelho.
    printf("[proxy-ts] sessao %u: GET (Range %s)\n", c->sessao, range);
    fflush(stdout); }
  // Uma conexao da mesma sessao usa a ingestao que ja esta em andamento.
  c->fluxo = pxFluxoPegar(c, NULL, NULL);
  if (c->fluxo) {
    printf("[proxy-ts] sessao %u: GET compartilha a ingestao HLS\n", c->sessao);
    fflush(stdout); pxServirFluxo(c); goto sair;
  }
  // O QUE A FONTE E: um trecho do comeco decide entre TS continuo e playlist.
  { long n = 0;
    int st = 0, er = 0;
    char fin[NV_MEDIA_URL_MAX];
    char *b;
    fin[0] = 0;
    if (cabs[0]) {
      // Com os cabecalhos do addon (#283): sem eles o CDN recusa, e a sonda
      // concluiria "nao e playlist" e mandaria o uMS direto — que e o caminho
      // que nao toca. O endereco final sai de um pedido a parte, de 64 bytes.
      char copia[512];
      const char *v[8];
      RedeMedida md;
      RedeControle ctl;
      memset(&md, 0, sizeof md);
      ctl.max_bytes = 65536; ctl.cancelado = NULL;
      snprintf(copia, sizeof copia, "%s", cabs);
      b = rede_baixar_bin_medido_controle(c->fonte, 8, pxVetor(copia, v), &ctl, &n, &md);
      st = md.status;
      if (b && n >= 7 && !strncmp(b, "#EXTM3U", 7) && st >= 200 && st < 300) {
        snprintf(copia, sizeof copia, "%s", cabs);
        if (!rede_url_final_cab(c->fonte, 8, pxVetor(copia, v), fin, sizeof fin, NULL)) fin[0] = 0;
      }
    } else
      b = rede_baixar_trecho_st(c->fonte, 8, 0, 65535, &n, &st, &er, fin, sizeof fin);
    if (b && n >= 7 && !strncmp(b, "#EXTM3U", 7) && (!st || (st >= 200 && st < 300))) {
      free(b);
      c->fluxo = pxFluxoPegar(c, fin[0] ? fin : c->fonte, cabs);
      if (c->fluxo) {
        printf("[proxy-ts] sessao %u: a fonte e playlist HLS; entregando TS continuo\n", c->sessao);
        fflush(stdout); pxServirFluxo(c);
      }
    } else {
      // TS CONTINUO (ou qualquer outra coisa): o player vai direto a fonte,
      // como antes do proxy. O 302 nao custa nada ao caminho que ja tocava.
      int ts = b && n > 376 && pxInicio((unsigned char *)b, n) >= 0;
      free(b);
      printf("[proxy-ts] sessao %u: a fonte %s (HTTP %d, %ld B): redirecionando o player\n",
             c->sessao, ts ? "ja e TS continuo" : "nao e playlist", st, n);
      atomic_store(&sessaoRedirecionada, c->sessao);
      fflush(stdout);
      snprintf(cab, sizeof cab, "HTTP/1.1 302 Found\r\nLocation: %s\r\nContent-Length: 0\r\n"
               "Connection: close\r\n\r\n", c->fonte);
      pxEnviar(c->s, cab, strlen(cab));
    }
  }
sair:
  if (c->fluxo) {
    PxConexao **p;
    pthread_mutex_lock(&c->fluxo->trava);
    for (p = &c->fluxo->clientes; *p && *p != c; p = &(*p)->proxima) {}
    if (*p) *p = c->proxima;
    if (--c->fluxo->leitores == 0) c->fluxo->semLeitorDesde = time(NULL);
    pthread_cond_broadcast(&c->fluxo->chegou);
    pthread_mutex_unlock(&c->fluxo->trava);
    pxFluxoSoltar(c->fluxo);
  }
  close(c->s);
  free(c);
  return NULL;
}

static void *pxOuvir(void *u) {
  (void)u;
  for (;;) {
    int s = accept(sockOuvir, NULL, NULL);
    PxConexao *c;
    pthread_t t;
    if (s < 0) { if (errno == EINTR) continue; usleep(200 * 1000); continue; }
#ifdef SO_NOSIGPIPE
    { int um = 1; setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &um, sizeof um); }
#endif
    { struct timeval tv = { 10, 0 };
      setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
      setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); }
    c = calloc(1, sizeof *c);
    if (!c) { close(s); continue; }
    c->s = s;
    if (pthread_create(&t, NULL, pxAtender, c) == 0) pthread_detach(t);
    else { close(s); free(c); }
  }
  return NULL;
}

static int pxSubir(void) {
  struct sockaddr_in a;
  socklen_t al = sizeof a;
  pthread_t t;
  int um = 1;
  if (sockOuvir >= 0) return 1;
  signal(SIGPIPE, SIG_IGN);
  sockOuvir = socket(AF_INET, SOCK_STREAM, 0);
  if (sockOuvir < 0) return 0;
  setsockopt(sockOuvir, SOL_SOCKET, SO_REUSEADDR, &um, sizeof um);
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  a.sin_port = 0;   // porta livre
  if (bind(sockOuvir, (struct sockaddr *)&a, sizeof a) < 0 || listen(sockOuvir, 8) < 0 ||
      getsockname(sockOuvir, (struct sockaddr *)&a, &al) < 0) {
    close(sockOuvir); sockOuvir = -1; return 0;
  }
  porta = ntohs(a.sin_port);
  if (pthread_create(&t, NULL, pxOuvir, NULL) != 0) { close(sockOuvir); sockOuvir = -1; return 0; }
  pthread_detach(t);
  printf("[proxy-ts] ouvindo em 127.0.0.1:%d\n", porta);
  fflush(stdout);
  return 1;
}

int proxyts_disponivel(void) { return 1; }

void proxyts_definir_cabecalhos(const char *cabs) {
  pthread_mutex_lock(&trava);
  snprintf(cabsPendentes, sizeof cabsPendentes, "%s", cabs ? cabs : "");
  pthread_mutex_unlock(&trava);
}

int proxyts_redirecionou(void) {
  unsigned s = atomic_load(&sessaoAtual);
  return s && atomic_load(&sessaoRedirecionada) == s;
}

int proxyts_url(const char *fonte, char *saida, size_t n) {
  unsigned s;
  if (!fonte || !fonte[0] || !saida || n < 40) return 0;
  pthread_mutex_lock(&trava);
  if (!pxSubir()) { pthread_mutex_unlock(&trava); return 0; }
  if (cancelarEmCurso) __atomic_store_n(cancelarEmCurso, 1, __ATOMIC_RELEASE);
  pxFluxoParar();
  snprintf(fonteAtual, sizeof fonteAtual, "%s", fonte);
  snprintf(cabsAtual, sizeof cabsAtual, "%s", cabsPendentes);
  modoHls = 0;
  s = atomic_fetch_add(&sessaoAtual, 1) + 1;
  pthread_mutex_unlock(&trava);
  snprintf(saida, n, "http://127.0.0.1:%d/live.ts?s=%u", porta, s);
  return 1;
}

int proxyts_url_hls(const char *fonte, char *saida, size_t n) {
  unsigned s;
  if (!fonte || !fonte[0] || !saida || n < 48) return 0;
  pthread_mutex_lock(&trava);
  if (!pxSubir()) { pthread_mutex_unlock(&trava); return 0; }
  if (cancelarEmCurso) __atomic_store_n(cancelarEmCurso, 1, __ATOMIC_RELEASE);
  pxFluxoParar();
  snprintf(fonteAtual, sizeof fonteAtual, "%s", fonte);
  snprintf(cabsAtual, sizeof cabsAtual, "%s", cabsPendentes);
  modoHls = 1;
  s = atomic_fetch_add(&sessaoAtual, 1) + 1;
  pthread_mutex_unlock(&trava);
  snprintf(saida, n, "http://127.0.0.1:%d/h.m3u8?s=%u", porta, s);
  printf("[proxy-hls] sessao %u: lista VOD pelo app\n", s);
  fflush(stdout);
  return 1;
}

void proxyts_parar(void) {
  pthread_mutex_lock(&trava);
  if (cancelarEmCurso) __atomic_store_n(cancelarEmCurso, 1, __ATOMIC_RELEASE);
  pxFluxoParar();
  atomic_fetch_add(&sessaoAtual, 1);
  fonteAtual[0] = 0;
  cabsAtual[0] = 0;
  pthread_mutex_unlock(&trava);
}

int proxyts_e_url(const char *url) {
  return url && !strncmp(url, "http://127.0.0.1:", 17) && (strstr(url, "/live.ts?s=") || strstr(url, "/h.m3u8?s="));
}

const char *proxyts_resolver(const char *url, char *buf, size_t n) {
  if (url && !strncmp(url, PROXYTS_HLS, 6)) {
    if (proxyts_url_hls(url + 6, buf, n)) return buf;
    return url + 6;
  }
  if (url && !strncmp(url, PROXYTS_PREFIXO, 8)) {
    if (proxyts_url(url + 8, buf, n)) return buf;
    return url + 8;
  }
  if (atomic_load(&sessaoAtual) && fonteAtual[0]) proxyts_parar();
  return url;
}

#endif
