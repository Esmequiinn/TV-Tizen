#ifndef TV_UI_H
#define TV_UI_H

#include "gfx.h"
#include "text.h"

#define T(s) i18n(s)
const char *i18n(const char *s);

#define UI_BRANCO 0xFFFFFF
#define UI_CINZA 0xA9B4C8
#define UI_APAGADO 0x6B7790
#define UI_AZUL 0x3D8BFF
#define UI_AZUL_CLARO 0x7CC4FF
#define UI_FUNDO 0x070C18
#define UI_PAINEL 0x111A2E
#define UI_PAINEL2 0x1A2540
#define UI_VERMELHO 0xE5484D

enum {
  UI_K_OK, UI_K_A, UI_K_B, UI_K_C, UI_K_D, UI_K_INFO, UI_K_GUIDE, UI_K_BACK, UI_K_CH,
  UI_K_LR, UI_K_UD, UI_K_RWFF, UI_K_NUM, UI_K_PRECH, UI_K_OK2, UI_K_LIST
};

void ui_cor(GfxRect r, float raio, unsigned cor, float a);
float ui_texto(TxtEstilo e, const char *s, float x, float y, unsigned cor, float a);
float ui_texto_corta(TxtEstilo e, const char *s, float x, float y, float maxW, unsigned cor, float a);
float ui_texto_dir(TxtEstilo e, const char *s, float xDir, float y, unsigned cor, float a);
float ui_texto_centro(TxtEstilo e, const char *s, float cx, float y, unsigned cor, float a);
float ui_largura(TxtEstilo e, const char *s);
float ui_altura(TxtEstilo e);
float ui_bloco(TxtEstilo e, const char *s, float x, float y, float w, float entre, int maxLinhas, unsigned cor, float a);
int ui_imagem(GfxRect r, const char *url, float raio, float a);
int ui_imagem_contida(GfxRect r, const char *url, float a);
void ui_logo(const char *logo, const char *nome, GfxRect caixa, float a);
float ui_tecla(float x, float y, int tipo, const char *rotulo, float a);
float ui_teclas_largura(const int *tipos, const char *const *rotulos, int n);
void ui_teclas(float xDir, float y, const int *tipos, const char *const *rotulos, int n, float a);
void ui_hora(long long t, char *dst, unsigned n);
void ui_hora_faixa(long long ini, long long fim, char *dst, unsigned n);
void ui_dia(long long t, char *dst, unsigned n);
void ui_progresso(GfxRect r, float frac, float a);
void ui_foco(GfxRect r, float raio, float a);
void ui_marca(float x, float y, float lado, float a);
void ui_fundo(void);
void ui_spinner(float cx, float cy, float raio, float a);

#endif
