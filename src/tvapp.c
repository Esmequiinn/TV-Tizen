#include "tvapp.h"
#include "tvui.h"
#include "tvcfg.h"
#include "tvstreamtp.h"
#include "tvlista.h"
#include "tvguia.h"
#include "tvtmdb.h"
#include "video.h"
#include "proxyts.h"
#include "atualizacao.h"
#include "celular.h"
#include "entrada_texto.h"
#include "qr.h"
#include "tex_cache.h"
#include "idiomacod.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef NV_VERSAO
#define NV_VERSAO "1.0.0"
#endif

enum { TELA_BOAS, TELA_INICIO, TELA_PLAYER, TELA_AJUSTES };
enum { MV_NADA, MV_CHEIO, MV_PREVIA };

static char dirArte[512];
static int tela = TELA_INICIO;
static int querSair;
static Uint32 agoraTk;
static long long agoraS;

static int canal = -1, opcao, viaProxy, naPrimeira = 1, tentouDireto, opcoesTentadas, religou, reintentoStp, semSinal, modoVideo;
static Uint32 tocouEm, prontoEm;
static GfxRect janelaPrevia = { 80, 56, 768, 432 };
static char marcadoChave[256], marcadoTitulo[240];

static Uint32 barraAte, okEm;
static int barraOffset, barraInfo;

static int listaAberta, listaSel, listaTopo;
static Uint32 listaMexeuEm;

static int grupoSel = -1;
static int *filtro, nFiltro, capFiltro;

static char numero[8];
static Uint32 numeroEm;

static char toastTxt[256];
static Uint32 toastAte;

static int avisoTela = -1;
static TvAviso avisoAtual;
static Uint32 avisoAte;

static int confirmarSair, confirmarFoco;

typedef struct {
  int tipo;
  int canal;
  int prog;
  char chave[256];
  char titulo[240];
  char canalNome[200];
  char icone[600];
  long long quando, ini, fim;
  int extras;
} Cartao;

#define FIL_MAX 40
static Cartao recentes[TV_RECENTES_MAX];
static int nRecentes;
static Cartao futebol[FIL_MAX];
static int nFutebol;
static Uint32 futebolEm;

enum { FI_RECENTES, FI_FUTEBOL, FI_N };
static int filVisivel[FI_N], filOrdem[FI_N], nFil;
static int filSel[FI_N];
static float filRolar[FI_N], filRolarAlvo[FI_N];

enum { ZONA_TOPO, ZONA_FILEIRAS, ZONA_GUIA };
static int zona = ZONA_FILEIRAS, filFoco;
static float rolagemInicio, rolagemAlvo;

static int gSel, gTopo, gProg = -1;
static long long gIni, gTempo;
static Uint32 gMexeuEm;
static float gTopoAnim;

static int ajSel;
static Uint32 ajStatusAte;

static int modal = -1, modalFoco;
static char modalTxt[TVCFG_URL];
static Qr modalQr;
static int modalQrOk;
static Uint32 modalCursor;

static int precisaMapear, guiaForcar, retomarVideo;
static int listaJaCarregou;

static void tocarCanal(int c, int op, int modo);
static Uint32 abrirEm;
static int adiarAbertura;
static int stpPend;
static char stpTok[48];
static Uint32 stpDesde;
static void pararVideo(void);
static void reconstruirFiltro(void);
static void abrirModal(int campo);

static const TvLista *L(void) { return tvlista(); }

static void toast(const char *s) {
  snprintf(toastTxt, sizeof toastTxt, "%s", s);
  toastAte = agoraTk + 2600;
}

static int nOpcoes(int c) {
  const TvLista *l = L();
  return l && c >= 0 && c < l->nCanais ? l->canais[c].nOp : 0;
}

static int progAtual(int c, long long t) {
  const TvLista *l = L();
  if (!l || c < 0 || c >= l->nCanais) return -1;
  return tvguia_prog_em(l->canais[c].epg, t);
}

static const char *progTitulo(int p) {
  const TvProg *q = tvguia_prog(p);
  return q ? tvguia_str(q->titulo) : "";
}

static const char *const ASP_NOME[] = { "Original", "Recortar", "Estirar", "Zoom leve", "Zoom cine", "Zoom ultra", "Ajustar alto", "Ajustar ancho" };
#define ASP_N 8
static int aspW, aspH;

static GfxRect aspectoRect(int modo) {
  const float tw = 1920.0f, th = 1080.0f, tela = tw / th;
  float q = video_largura() > 0 && video_altura() > 0 ? (float)video_largura() / (float)video_altura() : tela;
  float bw, bh, sx = 1.0f, sy = 1.0f;
  GfxRect r;
  switch (modo) {
    case 2: bw = tw; bh = th; break;
    case 1: case 3: case 4: case 6:
      if (q > tela) { bh = th; bw = bh * q; } else { bw = tw; bh = bw / q; }
      break;
    default:
      if (q > tela) { bw = tw; bh = bw / q; } else { bh = th; bw = bh * q; }
      break;
  }
  switch (modo) {
    case 1: sx = sy = (q > tela) ? q / tela : tela / q; break;
    case 2: if (q > tela) sy = q / tela; else sx = tela / q; break;
    case 3: sx = sy = 1.15f; break;
    case 4: sx = sy = 1.34f; break;
    case 5: sx = sy = 1.55f; break;
    case 6: if (q > tela) sx = sy = q / tela; break;
    case 7: if (q < tela) sx = sy = tela / q; break;
    default: break;
  }
  r.w = bw * sx;
  r.h = bh * sy;
  r.x = (tw - r.w) * 0.5f;
  r.y = (th - r.h) * 0.5f;
  return r;
}

static int aspectoRecorta(int modo) {
  GfxRect r = aspectoRect(modo);
  return r.x < -0.5f || r.y < -0.5f || r.x + r.w > 1920.5f || r.y + r.h > 1080.5f;
}

static const char *chaveCanal(void) {
  const TvLista *l = L();
  return l && canal >= 0 && canal < l->nCanais ? TV_S(l, l->canais[canal].chave) : "";
}

static int aspectoCanal(void) {
  int m = tvcfg_imagem(chaveCanal());
  return m < 0 || m >= ASP_N ? 0 : m;
}

static void aplicarAspecto(void) {
  GfxRect r, d;
  float qw = (float)video_largura(), qh = (float)video_altura();
  int sx, sy, sw, sh, modo = aspectoCanal();
  if (modo < 0 || modo >= ASP_N) modo = 0;
  if (!video_recorte_fonte() && aspectoRecorta(modo)) modo = 0;
  r = aspectoRect(modo);
  d.x = r.x < 0 ? 0 : r.x;
  d.y = r.y < 0 ? 0 : r.y;
  d.w = (r.x + r.w > 1920 ? 1920 : r.x + r.w) - d.x;
  d.h = (r.y + r.h > 1080 ? 1080 : r.y + r.h) - d.y;
  if (d.w < 1 || d.h < 1) { video_janela(0, 0, 1920, 1080); return; }
  if (qw < 2 || qh < 2 || !aspectoRecorta(modo)) {
    video_janela((int)(d.x + 0.5f), (int)(d.y + 0.5f), (int)(d.w + 0.5f), (int)(d.h + 0.5f));
    return;
  }
  sx = (int)((d.x - r.x) / r.w * qw + 0.5f) & ~1;
  sy = (int)((d.y - r.y) / r.h * qh + 0.5f) & ~1;
  sw = (int)(d.w / r.w * qw + 0.5f) & ~1;
  sh = (int)(d.h / r.h * qh + 0.5f) & ~1;
  if (sx < 0) sx = 0;
  if (sy < 0) sy = 0;
  if (sx + sw > (int)qw) sw = (int)qw - sx;
  if (sy + sh > (int)qh) sh = (int)qh - sy;
  video_janela_fonte(sx, sy, sw, sh, (int)(d.x + 0.5f), (int)(d.y + 0.5f), (int)(d.w + 0.5f), (int)(d.h + 0.5f));
}

static void aplicarJanela(void) {
  if (modoVideo == MV_CHEIO) aplicarAspecto();
  else if (modoVideo == MV_PREVIA) video_janela((int)janelaPrevia.x, (int)janelaPrevia.y, (int)janelaPrevia.w, (int)janelaPrevia.h);
}

#define VIA_N 512
static unsigned viaHash[VIA_N];
static signed char viaBoa[VIA_N];

static unsigned hashVia(const char *u) {
  unsigned h = 2166136261u;
  for (; *u; u++) { h ^= (unsigned char)*u; h *= 16777619u; }
  return h ? h : 1;
}

static int ehListaHls(const char *url) {
  size_t n = strcspn(url, "?#");
  const char *p = strstr(url, ".m3u8");
  return p && (size_t)(p - url) < n;
}

static int proxyPrimeiro(const char *url, const char *cab) {
  unsigned h = hashVia(url), i = h % VIA_N;
  if (viaHash[i] == h) return viaBoa[i];
  return !(ehListaHls(url) && !(cab && *cab));
}

static void lembrarVia(const char *url, int proxy) {
  unsigned h = hashVia(url), i = h % VIA_N;
  viaHash[i] = h;
  viaBoa[i] = (signed char)proxy;
}

static void iniciarOpcao(int primeira) {
  int proxy;
  const TvLista *l = L();
  const TvCanal *k;
  const TvOpcao *o;
  static char buf[4400], px[4600];
  const char *url, *cab, *alvo;
  abrirEm = 0;
  stpPend = 0;
  if (!l || canal < 0 || canal >= l->nCanais) return;
  k = &l->canais[canal];
  if (!k->nOp) return;
  if (opcao < 0 || opcao >= k->nOp) opcao = 0;
  o = &l->ops[k->op0 + opcao];
  url = TV_S(l, o->url);
  cab = TV_S(l, o->cab);
  int esStreamtp = 0;
  if (tvstreamtp_es(url)) {
    int st = tvstreamtp_async(url);
    if (st == 0) {
      snprintf(stpTok, sizeof stpTok, "%s", url);
      stpPend = 1;
      stpDesde = agoraTk;
      naPrimeira = primeira;
      video_parar();
      modoVideo = MV_CHEIO;
      semSinal = 0;
      tocouEm = agoraTk;
      prontoEm = 0;
      return;
    }
    if (st < 0) {
      if (opcao + 1 < k->nOp) { opcao++; iniciarOpcao(primeira); return; }
      semSinal = 1;
      video_parar();
      return;
    }
    { const char *real = tvstreamtp_cacheado(url);
      if (!real) {
        if (opcao + 1 < k->nOp) { opcao++; iniciarOpcao(primeira); return; }
        return;
      }
      cab = tvstreamtp_cab(url);
      url = real;
      esStreamtp = 1;
    }
  }
  alvo = url;
  naPrimeira = primeira;
  proxy = proxyPrimeiro(url, cab) ? primeira : !primeira;
  video_definir_cabecalhos(cab);
  video_definir_reconexao(0);
  video_definir_modo_live(0);
  viaProxy = 0;
  if (esStreamtp && proxyts_disponivel() && strlen(url) + 16 < sizeof buf) {
    proxyts_definir_cabecalhos(cab);
    snprintf(buf, sizeof buf, "%s%s", PROXYTS_HLS, url);
    alvo = buf;
    viaProxy = 1;
  } else if (proxy && proxyts_disponivel() && proxyts_candidata(url, 0) && strlen(url) + 16 < sizeof buf) {
    proxyts_definir_cabecalhos(cab);
    snprintf(buf, sizeof buf, "%s%s", PROXYTS_PREFIXO, url);
    alvo = buf;
    viaProxy = 1;
  } else proxyts_definir_cabecalhos("");
  aplicarJanela();
  printf("[tv] canal %d opcion %d/%d %s\n", canal + 1, opcao + 1, k->nOp, viaProxy ? "proxy" : "directo");
  fflush(stdout);
  video_tocar(proxyts_resolver(alvo, px, sizeof px));
  aplicarJanela();
  tocouEm = agoraTk;
  prontoEm = 0;
}

static void tocarCanal(int c, int op, int modo) {
  const TvLista *l = L();
  if (!l || c < 0 || c >= l->nCanais) return;
  if (c == canal && modoVideo != MV_NADA && !semSinal && op == opcao) {
    modoVideo = modo;
    aplicarJanela();
    return;
  }
  if (modo == MV_CHEIO && canal >= 0 && canal != c && canal < l->nCanais)
    snprintf(tvcfg.anterior, sizeof tvcfg.anterior, "%s", TV_S(l, l->canais[canal].chave));
  canal = c;
  opcao = op;
  modoVideo = modo;
  tentouDireto = 0;
  opcoesTentadas = 0;
  religou = 0;
  reintentoStp = 0;
  semSinal = 0;
  if (strcmp(tvcfg.ultimo, TV_S(l, l->canais[c].chave))) {
    snprintf(tvcfg.ultimo, sizeof tvcfg.ultimo, "%s", TV_S(l, l->canais[c].chave));
    tvcfg_salvar();
  }
  if (adiarAbertura) {
    abrirEm = agoraTk + 650;
    if (!abrirEm) abrirEm = 1;
    tocouEm = agoraTk;
    prontoEm = 0;
    return;
  }
  iniciarOpcao(1);
}

static void pararVideo(void) {
  abrirEm = 0;
  if (modoVideo != MV_NADA) video_parar();
  modoVideo = MV_NADA;
  retomarVideo = 0;
  prontoEm = 0;
}

static void ciclarAspecto(void) {
  int i, m = aspectoCanal();
  char b[96];
  for (i = 0; i < ASP_N; i++) {
    m = (m + 1) % ASP_N;
    if (video_recorte_fonte() || !aspectoRecorta(m)) break;
  }
  tvcfg_imagem_definir(chaveCanal(), m);
  if (modoVideo == MV_CHEIO) aplicarAspecto();
  snprintf(b, sizeof b, "%s: %s", T("Imagen"), T(ASP_NOME[m]));
  toast(b);
}

void player_ciclo_evento(Uint32 tipo) {
  if (tipo == SDL_APP_WILLENTERBACKGROUND || tipo == SDL_APP_DIDENTERBACKGROUND) {
    if (modoVideo != MV_NADA && canal >= 0 && !semSinal) {
      retomarVideo = modoVideo;
      video_parar();
    }
  } else if (tipo == SDL_APP_DIDENTERFOREGROUND && retomarVideo) {
    modoVideo = retomarVideo;
    retomarVideo = 0;
    agoraTk = SDL_GetTicks();
    tentouDireto = 0;
    opcoesTentadas = 0;
    religou = 0;
    reintentoStp = 0;
    iniciarOpcao(1);
  }
}

static void alternarFavorito(int c) {
  const TvLista *l = L();
  int on;
  if (!l || c < 0 || c >= l->nCanais) return;
  on = tvcfg_favorito_alternar(TV_S(l, l->canais[c].chave));
  toast(on ? T("Agregado a favoritos") : T("Quitado de favoritos"));
  if (grupoSel == -2) reconstruirFiltro();
}

static void mudarOpcao(int d) {
  int n = nOpcoes(canal);
  char b[96];
  if (canal < 0 || n < 1) return;
  if (n == 1) { toast(T("Este canal solo tiene una opción")); return; }
  opcao = ((opcao + d) % n + n) % n;
  tentouDireto = 0;
  opcoesTentadas = 0;
  religou = 0;
  reintentoStp = 0;
  semSinal = 0;
  if (modoVideo == MV_NADA) modoVideo = MV_CHEIO;
  iniciarOpcao(1);
  snprintf(b, sizeof b, T("Opción %d de %d"), opcao + 1, n);
  toast(b);
}

static int opcaoStreamtp(void) {
  const TvLista *l = L();
  const TvCanal *k;
  if (!l || canal < 0 || canal >= l->nCanais) return 0;
  k = &l->canais[canal];
  if (opcao < 0 || opcao >= k->nOp) return 0;
  return tvstreamtp_es(TV_S(l, l->ops[k->op0 + opcao].url));
}
static int idStreamtp(char *dst, size_t n) {
  const TvLista *l = L();
  const TvCanal *k;
  const char *u;
  if (!opcaoStreamtp()) return 0;
  k = &l->canais[canal];
  u = TV_S(l, l->ops[k->op0 + opcao].url);
  snprintf(dst, n, "%s", u);
  return 1;
}
static void proximaTentativa(void) {
  int n = nOpcoes(canal);
  int stp = opcaoStreamtp();
  char b[96], id[48];
  int esTgh = idStreamtp(id, sizeof id) && !strncmp(id, "tgh:", 4);
  if (stp && !esTgh && !prontoEm && reintentoStp < 2) {
    reintentoStp++;
    tvstreamtp_invalidar(id);
    iniciarOpcao(naPrimeira);
    return;
  }
  if (stp && esTgh && !prontoEm) {
    tvstreamtp_invalidar(id);
  }
  if (prontoEm && religou < 2) {
    religou++;
    iniciarOpcao(naPrimeira);
    return;
  }
  if (!stp && naPrimeira && !tentouDireto) {
    tentouDireto = 1;
    iniciarOpcao(0);
    return;
  }
  opcoesTentadas++;
  if (opcoesTentadas >= n) {
    semSinal = 1;
    video_parar();
    return;
  }
  opcao = (opcao + 1) % n;
  tentouDireto = 0;
  religou = 0;
  reintentoStp = 0;
  iniciarOpcao(1);
  snprintf(b, sizeof b, T("Probando opción %d de %d"), opcao + 1, n);
  if (modoVideo == MV_CHEIO) toast(b);
}

static void vigiarVideo(void) {
  int falhou = 0;
  if (stpPend) {
    int st = tvstreamtp_async(stpTok);
    if (st == 1) { stpPend = 0; iniciarOpcao(naPrimeira); return; }
    if (st < 0 || agoraTk - stpDesde > 30000) { stpPend = 0; proximaTentativa(); return; }
    return;
  }
  if (canal < 0 || modoVideo == MV_NADA || semSinal || retomarVideo) return;
  if (abrirEm) {
    if ((Sint32)(agoraTk - abrirEm) >= 0) iniciarOpcao(1);
    return;
  }
  if (modoVideo == MV_CHEIO && (video_largura() != aspW || video_altura() != aspH)) {
    aspW = video_largura();
    aspH = video_altura();
    aplicarAspecto();
  }
  if (video_pronto() && !prontoEm) {
    const TvLista *l = L();
    prontoEm = agoraTk;
    if (l && canal >= 0 && canal < l->nCanais && opcao < l->canais[canal].nOp)
      lembrarVia(TV_S(l, l->ops[l->canais[canal].op0 + opcao].url), viaProxy);
  }
  if (prontoEm && agoraTk - prontoEm > 30000) religou = 0;
  if (video_falhou() || video_terminou()) falhou = 1;
  else if (!prontoEm && agoraTk - tocouEm > 16000) falhou = 1;
  else if (prontoEm && video_bufferando_ms() > 20000) falhou = 1;
  if (falhou) proximaTentativa();
}

static void marcarRecente(void) {
  const TvLista *l = L();
  const char *titulo, *ico = "";
  long long fim = 0;
  int p;
  if (!l || canal < 0 || modoVideo != MV_CHEIO || !prontoEm || agoraTk - prontoEm < 8000) return;
  p = progAtual(canal, agoraS);
  titulo = p >= 0 ? progTitulo(p) : TV_S(l, l->canais[canal].nome);
  if (p >= 0) {
    ico = tvguia_str(tvguia_prog(p)->icone);
    fim = tvguia_prog(p)->fim;
  }
  if (!strcmp(marcadoChave, TV_S(l, l->canais[canal].chave)) && !strcmp(marcadoTitulo, titulo)) return;
  snprintf(marcadoChave, sizeof marcadoChave, "%s", TV_S(l, l->canais[canal].chave));
  snprintf(marcadoTitulo, sizeof marcadoTitulo, "%s", titulo);
  tvcfg_recente_marcar(marcadoChave, TV_S(l, l->canais[canal].nome), titulo, ico, fim);
  nRecentes = -1;
}

static void reconstruirFiltro(void) {
  const TvLista *l = L();
  int i;
  nFiltro = 0;
  if (!l) return;
  if (grupoSel >= l->nGrupos || grupoSel < -2) grupoSel = -1;
  if (capFiltro < l->nCanais) {
    int *nf = realloc(filtro, sizeof(int) * (size_t)(l->nCanais + 1));
    if (!nf) return;
    filtro = nf;
    capFiltro = l->nCanais;
  }
  for (i = 0; i < l->nCanais; i++) {
    if (grupoSel == -2) { if (tvcfg_favorito(TV_S(l, l->canais[i].chave))) filtro[nFiltro++] = i; }
    else if (grupoSel < 0 || l->canais[i].grupoIdx == grupoSel) filtro[nFiltro++] = i;
  }
}

static const char *grupoNome(int g) {
  const TvLista *l = L();
  if (g == -2) return T("Favoritos");
  if (!l || g < 0 || g >= l->nGrupos) return T("Todos los canales");
  return TV_S(l, l->grupos[g])[0] ? TV_S(l, l->grupos[g]) : T("Sin grupo");
}

static void mudarGrupo(int d) {
  const TvLista *l = L();
  if (!l) return;
  grupoSel += d;
  if (grupoSel < -2) grupoSel = l->nGrupos - 1;
  if (grupoSel >= l->nGrupos) grupoSel = -2;
  snprintf(tvcfg.grupo, sizeof tvcfg.grupo, "%s", grupoSel == -2 ? "\001favoritos" : grupoSel >= 0 ? TV_S(l, l->grupos[grupoSel]) : "");
  tvcfg_salvar();
  reconstruirFiltro();
}

static int posNoFiltro(int c) {
  int i;
  for (i = 0; i < nFiltro; i++) if (filtro[i] == c) return i;
  return -1;
}

static void carregarRecentes(void) {
  TvRecente r[TV_RECENTES_MAX];
  int n = tvcfg_recentes(r, TV_RECENTES_MAX), i;
  nRecentes = 0;
  for (i = 0; i < n; i++) {
    Cartao *c = &recentes[nRecentes];
    memset(c, 0, sizeof *c);
    c->tipo = FI_RECENTES;
    if (r[i].fim ? r[i].fim <= agoraS : r[i].quando + 3 * 3600 <= agoraS) continue;
    c->canal = tvlista_canal_por_chave(r[i].chave);
    if (c->canal < 0) continue;
    snprintf(c->chave, sizeof c->chave, "%s", r[i].chave);
    snprintf(c->titulo, sizeof c->titulo, "%s", r[i].titulo);
    snprintf(c->canalNome, sizeof c->canalNome, "%s", r[i].canal);
    snprintf(c->icone, sizeof c->icone, "%s", r[i].icone);
    c->quando = r[i].quando;
    c->prog = -1;
    nRecentes++;
  }
}

static int cmpFutebol(const void *a, const void *b) {
  const Cartao *x = a, *y = b;
  long long ag = (long long)time(NULL);
  int vx = x->ini <= ag, vy = y->ini <= ag;
  if (vx != vy) return vx ? -1 : 1;
  if (x->ini != y->ini) return x->ini < y->ini ? -1 : 1;
  return strcmp(x->titulo, y->titulo);
}

static void carregarFutebol(void) {
  const TvLista *l = L();
  const TvGuia *G = tvguia();
  int i, j;
  nFutebol = 0;
  futebolEm = agoraTk;
  if (!l || !G) return;
  for (i = 0; i < l->nCanais; i++) {
    int e = l->canais[i].epg, p0, np = tvguia_progs(e, &p0), k;
    for (k = p0; k < p0 + np; k++) {
      const TvProg *p = tvguia_prog(k);
      Cartao *c;
      if (!p || !p->futebol || p->fim <= agoraS || p->ini > agoraS + 26 * 3600) continue;
      for (j = 0; j < nFutebol; j++)
        if (futebol[j].ini == p->ini && !strcmp(futebol[j].titulo, tvguia_str(p->titulo))) break;
      if (j < nFutebol) { futebol[j].extras++; continue; }
      if (nFutebol >= FIL_MAX) {
        int pior = -1;
        for (j = 0; j < nFutebol; j++) if (futebol[j].ini > p->ini && (pior < 0 || futebol[j].ini > futebol[pior].ini)) pior = j;
        if (pior < 0 || futebol[pior].ini <= agoraS) continue;
        c = &futebol[pior];
      } else c = &futebol[nFutebol++];
      memset(c, 0, sizeof *c);
      c->tipo = FI_FUTEBOL;
      c->canal = i;
      c->prog = k;
      c->ini = p->ini;
      c->fim = p->fim;
      snprintf(c->titulo, sizeof c->titulo, "%s", tvguia_str(p->titulo));
      snprintf(c->canalNome, sizeof c->canalNome, "%s", TV_S(l, l->canais[i].nome));
      snprintf(c->chave, sizeof c->chave, "%s", TV_S(l, l->canais[i].chave));
    }
  }
  qsort(futebol, (size_t)nFutebol, sizeof(Cartao), cmpFutebol);
}

static void montarFileiras(void) {
  int i;
  if (nRecentes < 0) carregarRecentes();
  filVisivel[FI_RECENTES] = nRecentes > 0;
  filVisivel[FI_FUTEBOL] = nFutebol > 0;
  nFil = 0;
  for (i = 0; i < FI_N; i++) if (filVisivel[i]) filOrdem[nFil++] = i;
  if (filFoco >= nFil) filFoco = nFil ? nFil - 1 : 0;
}

static int naGuia(void) { return zona == ZONA_GUIA || (zona == ZONA_FILEIRAS && !nFil); }
static int filTamanho(int f) { return f == FI_RECENTES ? nRecentes : nFutebol; }
static Cartao *filCartao(int f, int i) { return f == FI_RECENTES ? &recentes[i] : &futebol[i]; }

static void guiaFocarCanal(int c) {
  int pos = posNoFiltro(c);
  if (pos < 0 && grupoSel >= 0) { grupoSel = -1; reconstruirFiltro(); pos = posNoFiltro(c); }
  if (pos < 0) pos = 0;
  gSel = pos;
  gTempo = agoraS;
  gIni = agoraS / 1800 * 1800;
  gProg = nFiltro ? progAtual(filtro[gSel], gTempo) : -1;
}

static void irInicio(int guia) {
  tela = TELA_INICIO;
  listaAberta = 0;
  barraAte = 0;
  montarFileiras();
  if (guia || !nFil) {
    zona = ZONA_GUIA;
    if (canal >= 0) guiaFocarCanal(canal);
    if (canal >= 0 && modoVideo != MV_NADA && !semSinal) { modoVideo = MV_PREVIA; aplicarJanela(); }
    else pararVideo();
    gMexeuEm = agoraTk;
  } else {
    zona = ZONA_FILEIRAS;
    pararVideo();
  }
}

static void irPlayer(int c, int op) {
  tela = TELA_PLAYER;
  listaAberta = 0;
  barraOffset = 0;
  barraInfo = 0;
  barraAte = agoraTk + 4500;
  tocarCanal(c, op, MV_CHEIO);
}

static int numeroDe(int c) {
  if (grupoSel == -2) {
    int pos = posNoFiltro(c);
    if (pos >= 0) return pos + 1;
  }
  return c + 1;
}

static int canalDoNumero(int n) {
  const TvLista *l = L();
  if (!l || n < 1) return -1;
  if (grupoSel == -2) return n <= nFiltro ? filtro[n - 1] : -1;
  return n <= l->nCanais ? n - 1 : -1;
}

static void zap(int d) {
  const TvLista *l = L();
  int n = l ? l->nCanais : 0, c, pos = posNoFiltro(canal);
  if (!n) return;
  if (pos >= 0 && nFiltro) c = filtro[((pos + d) % nFiltro + nFiltro) % nFiltro];
  else c = canal < 0 ? 0 : ((canal + d) % n + n) % n;
  adiarAbertura = 1;
  irPlayer(c, 0);
  adiarAbertura = 0;
}

static void anterior(void) {
  int c = tvlista_canal_por_chave(tvcfg.anterior);
  if (c < 0) { toast(T("No hay canal anterior")); return; }
  irPlayer(c, 0);
}

static void numeroConfirmar(void) {
  const TvLista *l = L();
  int c = canalDoNumero(atoi(numero));
  numero[0] = 0;
  if (!l || c < 0) { toast(T("Ese canal no existe")); return; }
  if (tela == TELA_INICIO && naGuia()) {
    zona = ZONA_GUIA;
    guiaFocarCanal(c);
    gMexeuEm = agoraTk;
    return;
  }
  if (tela == TELA_PLAYER && listaAberta) {
    int pos = posNoFiltro(c);
    if (pos < 0) { grupoSel = -1; reconstruirFiltro(); pos = c; }
    listaSel = pos;
    return;
  }
  irPlayer(c, 0);
}

static void avisoAlternar(int c, int p) {
  const TvLista *l = L();
  const TvProg *q = tvguia_prog(p);
  int on;
  if (!l || c < 0 || !q) return;
  if (q->ini <= agoraS) { toast(T("Este programa ya empezó")); return; }
  on = tvcfg_aviso_alternar(TV_S(l, l->canais[c].chave), TV_S(l, l->canais[c].nome), tvguia_str(q->titulo), q->ini, q->fim);
  toast(on ? T("Te avisaré cuando empiece") : T("Aviso eliminado"));
}

static int avisoMarcado(int c, int p) {
  const TvLista *l = L();
  const TvProg *q = tvguia_prog(p);
  if (!l || c < 0 || !q) return 0;
  return tvcfg_aviso_existe(TV_S(l, l->canais[c].chave), q->ini);
}

static void vigiarAvisos(void) {
  TvAviso *a;
  int n, i;
  static Uint32 ultimo;
  if (agoraTk - ultimo < 1000) return;
  ultimo = agoraTk;
  n = tvcfg_avisos(&a);
  for (i = 0; i < n; i++) {
    if (a[i].disparado || a[i].ini - 60 > agoraS) continue;
    if (a[i].fim && a[i].fim < agoraS) continue;
    avisoAtual = a[i];
    avisoTela = 1;
    avisoAte = agoraTk + 30000;
    tvcfg_aviso_disparado(i);
    break;
  }
  {
    static Uint32 limpo;
    if (agoraTk - limpo > 600000) { limpo = agoraTk; tvcfg_avisos_limpar_velhos(agoraS); }
  }
}

#include "tvapp_inicio.inc"
#include "tvapp_player.inc"
#include "tvapp_ajustes.inc"

int app_iniciar(const char *arte) {
  snprintf(dirArte, sizeof dirArte, "%s", arte ? arte : "");
  ui_arte_dir(dirArte);
  tvcfg_carregar();
  tvtmdb_iniciar();
  tvlista_iniciar();
  tvguia_iniciar();
  nRecentes = -1;
  agoraTk = SDL_GetTicks();
  agoraS = (long long)time(NULL);
  tela = tvcfg.lista[0] ? TELA_INICIO : TELA_BOAS;
  zona = ZONA_FILEIRAS;
  return 1;
}

int app_quer_sair(void) { return querSair; }

static char chaveAntes[256];

static void listaChegou(void) {
  const TvLista *l = L();
  int i;
  grupoSel = -1;
  if (!strcmp(tvcfg.grupo, "\001favoritos")) grupoSel = -2;
  else if (l && tvcfg.grupo[0])
    for (i = 0; i < l->nGrupos; i++)
      if (!strcmp(TV_S(l, l->grupos[i]), tvcfg.grupo)) { grupoSel = i; break; }
  reconstruirFiltro();
  if (canal >= 0) {
    int c = tvlista_canal_por_chave(chaveAntes[0] ? chaveAntes : tvcfg.ultimo);
    canal = c;
    if (c < 0) pararVideo();
  }
  precisaMapear = 1;
  nRecentes = -1;
  if (gSel >= nFiltro) gSel = 0;
  if (!listaJaCarregou) {
    listaJaCarregou = 1;
    if (tela == TELA_INICIO && modal < 0) {
      int c = tvlista_canal_por_chave(tvcfg.ultimo);
      if (c < 0 && l && l->nCanais) c = 0;
      if (c >= 0) irPlayer(c, 0);
    }
  }
}

void app_atualizar(float dt, Uint32 agora) {
  int i;
  agoraTk = agora;
  agoraS = (long long)time(NULL);
  chaveAntes[0] = 0;
  if (canal >= 0 && L()) snprintf(chaveAntes, sizeof chaveAntes, "%s", tvlista_canal_chave(canal));
  if (tvlista_bombear()) listaChegou();
  if (tvguia_bombear()) precisaMapear = 1;
  if (precisaMapear && L()) {
    precisaMapear = 0;
    tvguia_mapear(L());
    carregarFutebol();
    nRecentes = -1;
    if (gSel < nFiltro) gProg = progAtual(filtro[gSel], gTempo > 0 ? gTempo : agoraS);
  }
  if (L() && (tvlista_estado() == TVL_PARADO || tvlista_estado() == TVL_ERRO)) {
    tvguia_atualizar(L(), guiaForcar);
    if (tvguia_estado() == TVG_REDE) guiaForcar = 0;
  }
  if (agoraTk - futebolEm > 60000) {
    carregarFutebol();
    nRecentes = -1;
  }
  if (nRecentes < 0) carregarRecentes();
  montarFileiras();
  vigiarVideo();
  marcarRecente();
  vigiarAvisos();
  if (numero[0] && agoraTk - numeroEm > 1600) numeroConfirmar();
  if (avisoTela >= 0 && agoraTk > avisoAte) avisoTela = -1;
  if (tela == TELA_INICIO || tela == TELA_AJUSTES) {
    atualizacao_verificar();
    if (modal < 0 && avisoTela < 0 && !confirmarSair) atualizacao_mostrar_se_houver();
  }
  atualizacao_atualizar(dt, agora);
  if (modal >= 0) modalAtualizar();
  if (tela == TELA_INICIO) inicioAtualizar(dt);
  if (tela == TELA_PLAYER) playerAtualizar(dt);
  for (i = 0; i < FI_N; i++) filRolar[i] += (filRolarAlvo[i] - filRolar[i]) * fminf(1.0f, dt * 14.0f);
  rolagemInicio += (rolagemAlvo - rolagemInicio) * fminf(1.0f, dt * 12.0f);
  if (fabsf(rolagemAlvo - rolagemInicio) < 0.5f) rolagemInicio = rolagemAlvo;
  if (atualizacao_busca_achou()) atualizacao_abrir();
}

static int ehDigito(const SDL_Event *e) {
  return e->type == SDL_KEYDOWN && e->key.keysym.sym >= SDLK_0 && e->key.keysym.sym <= SDLK_9;
}

void app_evento(const SDL_Event *e) {
  SDL_Keycode k;
  if (modal >= 0) { modalEvento(e); return; }
  if (atualizacao_aberta()) { atualizacao_evento(e); return; }
  if (e->type != SDL_KEYDOWN) return;
  k = e->key.keysym.sym;
  if (avisoTela >= 0) {
    if (k == SDLK_RETURN) {
      int c = tvlista_canal_por_chave(avisoAtual.chave);
      avisoTela = -1;
      if (c >= 0) irPlayer(c, 0);
      return;
    }
    if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) { avisoTela = -1; return; }
  }
  if (confirmarSair) {
    if (k == SDLK_LEFT || k == SDLK_RIGHT) confirmarFoco = !confirmarFoco;
    else if (k == SDLK_RETURN) { if (confirmarFoco == 0) querSair = 1; confirmarSair = 0; }
    else if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) confirmarSair = 0;
    return;
  }
  if (tela != TELA_AJUSTES && tela != TELA_BOAS && ehDigito(e) && L()) {
    size_t n = strlen(numero);
    if (n < 5) { numero[n] = (char)k; numero[n + 1] = 0; }
    numeroEm = agoraTk;
    return;
  }
  if (numero[0] && k == SDLK_RETURN) { numeroConfirmar(); return; }
  if (numero[0] && (k == SDLK_AC_BACK || k == SDLK_BACKSPACE)) { numero[0] = 0; return; }
  if (k == K_PRECH && L()) { anterior(); return; }
  if (k == K_GUIA && L() && tela != TELA_BOAS) {
    if (tela == TELA_INICIO && naGuia()) { if (canal >= 0 && !semSinal) irPlayer(canal, opcao); return; }
    irInicio(1);
    return;
  }
  switch (tela) {
    case TELA_BOAS: boasEvento(k); break;
    case TELA_INICIO: inicioEvento(k); break;
    case TELA_PLAYER: playerEvento(k); break;
    case TELA_AJUSTES: ajustesEvento(k); break;
  }
}

static void desenharToast(void) {
  float a, w;
  if (!toastTxt[0] || agoraTk > toastAte) return;
  a = fminf(1.0f, (float)(toastAte - agoraTk) / 300.0f);
  w = ui_largura(TXT_BODY, toastTxt) + 56.0f;
  ui_cor((GfxRect){ 960.0f - w * 0.5f, 48, w, 60 }, 0.5f, 0x0E1628, 0.94f * a);
  ui_texto_centro(TXT_BODY, toastTxt, 960.0f, 48 + (60 - ui_altura(TXT_BODY)) * 0.5f, UI_BRANCO, a);
}

static void desenharNumero(void) {
  const TvLista *l = L();
  int n;
  GfxRect r = { 1520, 60, 320, 150 };
  if (!numero[0]) return;
  n = canalDoNumero(atoi(numero));
  ui_cor(r, 0.12f, 0x0E1628, 0.95f);
  ui_texto_dir(TXT_PLR_TITULO, numero, r.x + r.w - 28, r.y + 14, UI_BRANCO, 1.0f);
  if (l && n >= 0) ui_texto_corta(TXT_CAPTION, TV_S(l, l->canais[n].nome), r.x + 28, r.y + 100, r.w - 56, UI_CINZA, 1.0f);
  else ui_texto(TXT_CAPTION, T("Sin canal"), r.x + 28, r.y + 100, UI_APAGADO, 1.0f);
}

static void desenharAviso(void) {
  GfxRect r = { 1240, 760, 620, 250 };
  const int t[] = { UI_K_OK, UI_K_BACK };
  const char *ro[] = { T("Ver ahora"), T("Cerrar") };
  int c;
  if (avisoTela < 0) return;
  c = tvlista_canal_por_chave(avisoAtual.chave);
  ui_cor(r, 0.08f, 0x0E1628, 0.97f);
  ui_cor((GfxRect){ r.x, r.y, 8, r.h }, 0.0f, UI_AZUL, 1.0f);
  ui_texto(TXT_G22M, T("Está por empezar"), r.x + 36, r.y + 28, UI_AZUL_CLARO, 1.0f);
  ui_texto_corta(TXT_G28B, avisoAtual.titulo, r.x + 36, r.y + 66, r.w - 72, UI_BRANCO, 1.0f);
  if (c >= 0) ui_logo(tvlista_canal_logo(c), avisoAtual.canal, (GfxRect){ r.x + 36, r.y + 116, 80, 48 }, 1.0f);
  ui_texto_corta(TXT_CAPTION, avisoAtual.canal, r.x + 132, r.y + 128, r.w - 170, UI_CINZA, 1.0f);
  ui_teclas(r.x + r.w - 36, r.y + r.h - 62, t, ro, 2, 1.0f);
}

static void desenharSair(void) {
  GfxRect r = { 610, 360, 700, 300 };
  const char *b[2] = { T("Salir"), T("Cancelar") };
  int i;
  if (!confirmarSair) return;
  ui_cor((GfxRect){ 0, 0, 1920, 1080 }, 0.0f, 0x000000, 0.6f);
  ui_cor(r, 0.08f, 0x111A2E, 1.0f);
  ui_marca(r.x + 40, r.y + 40, 72, 1.0f);
  ui_texto(TXT_HEADLINE, T("¿Salir de TV?"), r.x + 136, r.y + 56, UI_BRANCO, 1.0f);
  for (i = 0; i < 2; i++) {
    GfxRect bb = { r.x + 40 + (float)i * 320, r.y + r.h - 120, 300, 76 };
    int f = confirmarFoco == i;
    ui_cor(bb, 0.5f, f ? 0xFFFFFF : 0x22304F, 1.0f);
    ui_texto_centro(TXT_BODY, b[i], bb.x + bb.w * 0.5f, bb.y + (bb.h - ui_altura(TXT_BODY)) * 0.5f, f ? 0x0B1020 : UI_BRANCO, 1.0f);
  }
}

void app_desenhar(void) {
  switch (tela) {
    case TELA_BOAS: boasDesenhar(); break;
    case TELA_INICIO: inicioDesenhar(); break;
    case TELA_PLAYER: playerDesenhar(); break;
    case TELA_AJUSTES: ajustesDesenhar(); break;
  }
  desenharNumero();
  desenharAviso();
  desenharToast();
  desenharSair();
  if (modal >= 0) modalDesenhar();
  if (atualizacao_aberta()) atualizacao_desenhar(agoraTk);
}
