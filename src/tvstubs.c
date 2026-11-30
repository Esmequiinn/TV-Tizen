#include <SDL2/SDL.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "ajustes.h"
#include "gfx.h"
#include "ponteiro.h"
#include "ilha.h"
#include "audioescolha.h"
#include "faixasmkv.h"
#include "dts/dts_overlay.h"
#include "streams.h"
#include "tvcfg.h"

void ajustes_acento(float *r, float *g, float *b) { *r = 0.22f; *g = 0.55f; *b = 1.0f; }
float ajustes_acento_tinta(float *r, float *g, float *b) { ajustes_acento(r, g, b); return 1.0f; }
int ajustes_animacoes_reduzidas(void) { return 0; }
int ajustes_audio_offset_ms(void) { return 0; }
float ajustes_conteudo_x(void) { return 96.0f; }
int ajustes_dts_ac3(void) { return 0; }
int ajustes_dts_tpk_modo(void) { return 2; }
int ajustes_foco_acento(void) { return 0; }
int ajustes_idioma(void) { return tvcfg_idioma(); }
int ajustes_livetv_resolucao(void) { return 0; }
int ajustes_profundidade(void) { return 0; }
float ajustes_profundidade_brilho(void) { return 0.0f; }
int ajustes_relogio_12h(void) { return tvcfg_relogio_12h(); }
float ajustes_suavizar_degrades(void) { return 1.0f; }
int ajustes_tinta_foco(void) { return 18; }
int ajustes_vidro(void) { return 0; }
int ajustes_vidro_contorno(void) { return 0; }
int ajustes_vidro_fosco(void) { return 0; }
float ajustes_vidro_opacidade(void) { return 0.92f; }
int ajustes_vidro_qualidade(void) { return 1; }

void arte_bytes_registrar(const char *url, const void *b, long n) { (void)url; (void)b; (void)n; }
int arte_fonte_resolver(const char *url, char *saida, size_t tam) { (void)url; (void)saida; (void)tam; return 0; }
int arte_reserva_url(const char *url, char *saida, size_t tam) { (void)url; (void)saida; (void)tam; return 0; }

int audioesc_dts_truehd(const char *codec, const char *rotulo) { (void)codec; (void)rotulo; return 0; }
int audioesc_escolher(const AudioCand *c, int n, int *origem) { (void)c; (void)n; if (origem) *origem = 0; return 0; }
const char *audioesc_origem_nome(int origem) { (void)origem; return ""; }

double capmkv_creditos(double dur) { (void)dur; return 0.0; }
void capmkv_iniciar(const char *url) { (void)url; }
void capmkv_zerar(void) {}

void cdnlink_lembrar(const char *orig, const char *final, const char *cabecalhos, uint64_t sessao) {
  (void)orig; (void)final; (void)cabecalhos; (void)sessao;
}
int cdnlink_origem_ok(const char *orig) { (void)orig; return 0; }
int cdnlink_recente(const char *orig, const char *cabecalhos, unsigned maxMs, char *dst, unsigned tam, unsigned *idadeMs) {
  (void)orig; (void)cabecalhos; (void)maxMs; (void)dst; (void)tam; (void)idadeMs; return 0;
}
int cdnlink_resolver(const char *orig, const char *cabecalhos, int segundos, char *dst, unsigned tam, unsigned *ms) {
  (void)orig; (void)cabecalhos; (void)segundos; (void)dst; (void)tam; (void)ms; return 0;
}
unsigned cdnlink_validade_ms(void) { return 0; }
void (*stream_cdn_lembrar)(const char *orig, const char *final, const char *cabecalhos, uint64_t sessao);

int debrid_tb_link(int usenet, int id, int arquivo, char *url, unsigned n) {
  (void)usenet; (void)id; (void)arquivo; (void)url; (void)n; return 0;
}

int dts_overlay_draw(DtsPlayback *p, double seconds, float x, float y, float w, float h, int video_w, int video_h, float alpha) {
  (void)p; (void)seconds; (void)x; (void)y; (void)w; (void)h; (void)video_w; (void)video_h; (void)alpha; return 0;
}
void dts_remux_set_audio_offset_ms(int ms) { (void)ms; }
int dts_tpk_abrir(const char *url, const char *headers, int audio_ordinal, int stereo_aac, int modo, double inicio, char *out, size_t n) {
  (void)url; (void)headers; (void)audio_ordinal; (void)stereo_aac; (void)modo; (void)inicio; (void)out; (void)n; return 0;
}
const char *dts_tpk_caminho(void) { return ""; }
int dts_tpk_disponivel(void) { return 0; }
double dts_tpk_duracao(void) { return 0.0; }
int dts_tpk_e_url(const char *url) { (void)url; return 0; }
const char *dts_tpk_erro(void) { return ""; }
int dts_tpk_estado(void) { return 0; }
void dts_tpk_fechar(void) {}
double dts_tpk_inicio_stream(void) { return 0.0; }
const char *dts_tpk_modo_nome(int modo) { (void)modo; return ""; }
int dts_tpk_prebuffer_ms(void) { return 0; }
int dts_tpk_sem_indice(void) { return 0; }
int dts_tpk_url_em(double s, char *out, size_t n) { (void)s; (void)out; (void)n; return 0; }

int faixasmkv_acrescentar_imagem(VideoFaixa *leg, int nLeg, int max, const MkvFaixa *fx, int n) {
  (void)leg; (void)max; (void)fx; (void)n; return nLeg;
}
int faixasmkv_aplicar(VideoFaixa *aud, int nAud, VideoFaixa *leg, int nLeg, const MkvFaixa *fx, int n) {
  (void)aud; (void)nAud; (void)leg; (void)nLeg; (void)fx; (void)n; return 0;
}
const char *faixasmkv_codec(const char *codecId) { (void)codecId; return ""; }
int faixasmkv_imagem_overlay(const char *codecId) { (void)codecId; return 0; }
int faixasmkv_tem_imagem(const MkvFaixa *fx, int n) { (void)fx; (void)n; return 0; }

void gpun_descartar_cor(int padrao) { (void)padrao; }

void ilha_atividade_ex(const char *texto, float progresso, const char *icone) { (void)texto; (void)progresso; (void)icone; }
void ilha_avisar(const char *chave, int tipo, const char *icone, const char *texto, unsigned ms, int tecla) {
  (void)chave; (void)tipo; (void)icone; (void)texto; (void)ms; (void)tecla;
}
void ilha_avisar_ex(const IlhaAvisoEx *a) { (void)a; }
int ilha_rect(float *x, float *y, float *w, float *h) { (void)x; (void)y; (void)w; (void)h; return 0; }

const char *legfontes_caminho(int slot) { (void)slot; return NULL; }
unsigned legfontes_revisao(void) { return 0; }

void mkvass_aceitar_imagem(int sim) { (void)sim; }
void mkvass_aceitar_texto(int sim) { (void)sim; }
int mkvass_cabecalho(const char *url, unsigned char **buf, long *n) { (void)url; if (buf) *buf = NULL; if (n) *n = 0; return 0; }

int mkvfix_e_url(const char *url) { (void)url; return 0; }
int mkvfix_estado(void) { return 0; }
int mkvfix_ocultas(void) { return 0; }
void mkvfix_parar(void) {}
int mkvfix_relay(void) { return 0; }
void mkvfix_sondar(const char *url, const char *cabecalhos, const char *origem) { (void)url; (void)cabecalhos; (void)origem; }
void mkvfix_sondar_arquivo(const char *url, const char *cabecalhos, int usenet, int item, int file) {
  (void)url; (void)cabecalhos; (void)usenet; (void)item; (void)file;
}
void mkvfix_sondar_relay(const char *url, const char *cabecalhos, const char *origem) { (void)url; (void)cabecalhos; (void)origem; }
int mkvfix_url(char *out, size_t n) { (void)out; (void)n; return 0; }

void player_ciclo_evento(Uint32 tipo) { (void)tipo; }

void plrui_botao_repouso(GfxRect r, float a) { gfx_cor(r, 0.5f, 1.0f, 1.0f, 1.0f, 0.12f * a); }
void plrui_pilula_foco(GfxRect r, float a) { gfx_cor(r, 0.5f, 1.0f, 1.0f, 1.0f, a); }
int plrui_tinta(void) { return 18; }

void ponteiro_alvo(float x, float y, float w, float h, PonteiroFn focar, PonteiroFn ativar, int a, int b) {
  (void)x; (void)y; (void)w; (void)h; (void)focar; (void)ativar; (void)a; (void)b;
}

int posterprov_e_provedor(const char *url) { (void)url; return 0; }
void posterprov_hook_estado(int (*fn)(const char *url)) { (void)fn; }
void posterprov_portao_entrar(void) {}
void posterprov_portao_sair(void) {}
const char *posterprov_redigir(const char *url, char *out, size_t n) { (void)out; (void)n; return url; }

int perftv_enabled, perftv_uploads, perftv_blur, perftv_glass;

#ifndef NV_TPK
int cacheboost_ganho_estado(void) { return 0; }
#endif

#ifdef NV_TPK
__attribute__((visibility("default"))) void nv_tpk_apps_registrar(void (*listar)(void), void (*abrir)(const char *), void (*loja)(const char *)) {
  (void)listar; (void)abrir; (void)loja;
}
__attribute__((visibility("default"))) void nv_tpk_app(const char *id, const char *nome) { (void)id; (void)nome; }
#endif
