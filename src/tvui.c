#include "tvui.h"
#include <SDL2/SDL.h>
#include "tex_cache.h"
#include "tvcfg.h"
#include "layout.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static char dirArteUi[512];

void ui_arte_dir(const char *d) { snprintf(dirArteUi, sizeof dirArteUi, "%s", d ? d : ""); }

#define RGB(c) (int)(((c) >> 16) & 255), (int)(((c) >> 8) & 255), (int)((c) & 255)
#define RGBF(c) ((float)(((c) >> 16) & 255) / 255.0f), ((float)(((c) >> 8) & 255) / 255.0f), ((float)((c) & 255) / 255.0f)

void ui_cor(GfxRect r, float raio, unsigned cor, float a) {
  if (a <= 0.003f || r.w <= 0.0f || r.h <= 0.0f) return;
  gfx_cor(r, raio, RGBF(cor), a);
}

float ui_texto(TxtEstilo e, const char *s, float x, float y, unsigned cor, float a) {
  TxtLinha l;
  if (!s || !*s || a <= 0.003f) return 0.0f;
  l = txt_linha(e, s, RGB(cor), 255);
  txt_desenhar_alpha(l, x, y, a);
  return (float)l.w;
}

float ui_texto_corta(TxtEstilo e, const char *s, float x, float y, float maxW, unsigned cor, float a) {
  TxtLinha l;
  if (!s || !*s || a <= 0.003f || maxW < 8.0f) return 0.0f;
  l = txt_linha_corta(e, s, RGB(cor), 255, maxW);
  txt_desenhar_alpha(l, x, y, a);
  return (float)l.w;
}

float ui_texto_dir(TxtEstilo e, const char *s, float xDir, float y, unsigned cor, float a) {
  TxtLinha l;
  if (!s || !*s || a <= 0.003f) return 0.0f;
  l = txt_linha(e, s, RGB(cor), 255);
  txt_desenhar_alpha(l, xDir - (float)l.w, y, a);
  return (float)l.w;
}

float ui_texto_centro(TxtEstilo e, const char *s, float cx, float y, unsigned cor, float a) {
  TxtLinha l;
  if (!s || !*s || a <= 0.003f) return 0.0f;
  l = txt_linha(e, s, RGB(cor), 255);
  txt_desenhar_alpha(l, cx - (float)l.w * 0.5f, y, a);
  return (float)l.w;
}

float ui_largura(TxtEstilo e, const char *s) { return s && *s ? (float)txt_largura(e, s) : 0.0f; }

float ui_altura(TxtEstilo e) {
  int corpo = 0;
  txt_estilo_medidas(e, &corpo, NULL);
  return (float)corpo * 1.25f;
}

float ui_bloco(TxtEstilo e, const char *s, float x, float y, float w, float entre, int maxLinhas, unsigned cor, float a) {
  if (!s || !*s || a <= 0.003f) return 0.0f;
  return txt_bloco_corta(e, s, RGB(cor), x, y, w, entre, a, maxLinhas);
}

int ui_imagem(GfxRect r, const char *url, float raio, float a) {
  GLuint t;
  if (!url || !*url || a <= 0.003f) return 0;
  t = tex_obter_larg(url, r.w);
  if (!t) return 0;
  gfx_card_forcar_cover_atual = 1.0f;
  gfx_tex_aspect_atual = tex_aspecto(url);
  gfx_rect(r, t, GFX_CARD, 0.0f, 0.0f, 0.0f, raio, 0, 0, 0, a);
  gfx_tex_aspect_atual = 0.0f;
  gfx_card_forcar_cover_atual = 0.0f;
  return 1;
}

int ui_imagem_contida(GfxRect r, const char *url, float a) {
  GLuint t;
  float ap, w, h;
  if (!url || !*url || a <= 0.003f) return 0;
  t = tex_obter_larg(url, r.w);
  ap = tex_aspecto(url);
  if (!t || ap <= 0.0f) return 0;
  w = r.w;
  h = w / ap;
  if (h > r.h) { h = r.h; w = h * ap; }
  gfx_tex_aspect_atual = 0.0f;
  gfx_rect((GfxRect){ r.x + (r.w - w) * 0.5f, r.y + (r.h - h) * 0.5f, w, h }, t, GFX_TEXTO, 0, 0, 0, 0.0f, 1, 1, 1, a);
  return 1;
}

static void iniciais(const char *nome, char *dst, size_t n) {
  size_t o = 0;
  int novo = 1;
  for (; nome && *nome && o + 1 < n && o < 3; nome++) {
    unsigned char c = (unsigned char)*nome;
    if (c == ' ' || c == '-' || c == '_' || c == '.' || c == '|' || c == ':') { novo = 1; continue; }
    if (novo && c < 0x80 && ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) {
      dst[o++] = (char)((c >= 'a' && c <= 'z') ? c - 32 : c);
    }
    novo = 0;
  }
  dst[o] = 0;
}

void ui_logo(const char *logo, const char *nome, GfxRect caixa, float a) {
  char ini[8];
  if (ui_imagem_contida(caixa, logo, a)) return;
  {
    float lado = caixa.h < caixa.w ? caixa.h : caixa.w;
    GfxRect az = { caixa.x + (caixa.w - lado) * 0.5f, caixa.y + (caixa.h - lado) * 0.5f, lado, lado };
    TxtEstilo e = lado >= 80.0f ? TXT_HEADLINE : TXT_CW_BADGE;
    ui_cor(az, 0.22f, UI_PAINEL2, a);
    iniciais(nome, ini, sizeof ini);
    if (ini[0]) {
      TxtLinha l = txt_linha_corta(e, ini, RGB(UI_CINZA), 255, lado - 6.0f);
      txt_desenhar_alpha(l, az.x + (az.w - (float)l.w) * 0.5f, az.y + (az.h - (float)l.h) * 0.5f, a);
    }
  }
}

static void teclaCor(int tipo, unsigned *fundo, unsigned *tinta, const char **letra) {
  *tinta = 0x0B1020;
  *letra = "";
  switch (tipo) {
    case UI_K_A: *fundo = 0xE5484D; *letra = "A"; *tinta = 0xFFFFFF; break;
    case UI_K_B: *fundo = 0x30A46C; *letra = "B"; *tinta = 0xFFFFFF; break;
    case UI_K_C: *fundo = 0xF5C542; *letra = "C"; break;
    case UI_K_D: *fundo = 0x3D8BFF; *letra = "D"; *tinta = 0xFFFFFF; break;
    case UI_K_OK: *fundo = 0xFFFFFF; *letra = "OK"; break;
    case UI_K_OK2: *fundo = 0xFFFFFF; *letra = "OK ×2"; break;
    case UI_K_INFO: *fundo = 0xFFFFFF; *letra = "INFO"; break;
    case UI_K_GUIDE: *fundo = 0xFFFFFF; *letra = "GUIDE"; break;
    case UI_K_LIST: *fundo = 0xFFFFFF; *letra = "CH LIST"; break;
    case UI_K_BACK: *fundo = 0xFFFFFF; *letra = "↩"; break;
    case UI_K_CH: *fundo = 0xFFFFFF; *letra = "CH ▲▼"; break;
    case UI_K_LR: *fundo = 0xFFFFFF; *letra = "◀ ▶"; break;
    case UI_K_UD: *fundo = 0xFFFFFF; *letra = "▲ ▼"; break;
    case UI_K_RWFF: *fundo = 0xFFFFFF; *letra = "◀◀  ▶▶"; break;
    case UI_K_NUM: *fundo = 0xFFFFFF; *letra = "0-9"; break;
    case UI_K_PRECH: *fundo = 0xFFFFFF; *letra = "PRE-CH"; break;
    default: *fundo = 0xFFFFFF; break;
  }
}

static float teclaLargura(int tipo, const char *rotulo) {
  unsigned f, t;
  const char *letra;
  float w;
  teclaCor(tipo, &f, &t, &letra);
  if (tipo >= UI_K_A && tipo <= UI_K_D) w = 34.0f;
  else w = ui_largura(TXT_CW_BADGE, letra) + 24.0f;
  if (rotulo && *rotulo) w += 12.0f + ui_largura(TXT_CAPTION, rotulo);
  return w;
}

float ui_tecla(float x, float y, int tipo, const char *rotulo, float a) {
  unsigned f, t;
  const char *letra;
  float w;
  teclaCor(tipo, &f, &t, &letra);
  if (tipo >= UI_K_A && tipo <= UI_K_D) {
    GfxRect c = { x, y, 34.0f, 34.0f };
    ui_cor(c, 0.5f, f, a);
    {
      TxtLinha l = txt_linha(TXT_CW_BADGE, letra, RGB(t), 255);
      txt_desenhar_alpha(l, c.x + (c.w - (float)l.w) * 0.5f, c.y + (c.h - (float)l.h) * 0.5f, a);
    }
    w = 34.0f;
  } else {
    TxtLinha l = txt_linha(TXT_CW_BADGE, letra, RGB(t), 255);
    GfxRect c = { x, y, (float)l.w + 24.0f, 34.0f };
    ui_cor(c, 0.28f, f, 0.92f * a);
    txt_desenhar_alpha(l, c.x + 12.0f, c.y + (c.h - (float)l.h) * 0.5f, a);
    w = c.w;
  }
  if (rotulo && *rotulo) w += 12.0f + ui_texto(TXT_CAPTION, rotulo, x + w + 12.0f, y + (34.0f - ui_altura(TXT_CAPTION)) * 0.5f + 1.0f, UI_CINZA, a);
  return w;
}

float ui_teclas_largura(const int *tipos, const char *const *rotulos, int n) {
  float w = 0.0f;
  int i;
  for (i = 0; i < n; i++) w += teclaLargura(tipos[i], rotulos[i]) + (i ? 36.0f : 0.0f);
  return w;
}

void ui_teclas(float xDir, float y, const int *tipos, const char *const *rotulos, int n, float a) {
  float x = xDir - ui_teclas_largura(tipos, rotulos, n);
  int i;
  for (i = 0; i < n; i++) x += ui_tecla(x, y, tipos[i], rotulos[i], a) + 36.0f;
}

void ui_hora(long long t, char *dst, unsigned n) {
  time_t tt = (time_t)t;
  struct tm tmv;
  localtime_r(&tt, &tmv);
  if (tvcfg.h12) {
    int h = tmv.tm_hour % 12;
    snprintf(dst, n, "%d:%02d %s", h ? h : 12, tmv.tm_min, tmv.tm_hour < 12 ? "a. m." : "p. m.");
  } else snprintf(dst, n, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
}

void ui_hora_faixa(long long ini, long long fim, char *dst, unsigned n) {
  char a[24], b[24];
  ui_hora(ini, a, sizeof a);
  ui_hora(fim, b, sizeof b);
  snprintf(dst, n, "%s – %s", a, b);
}

void ui_dia(long long t, char *dst, unsigned n) {
  static const char *const DIAS[] = { "Domingo", "Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado" };
  time_t tt = (time_t)t, ag = time(NULL);
  struct tm a, b;
  localtime_r(&tt, &a);
  localtime_r(&ag, &b);
  if (a.tm_yday == b.tm_yday && a.tm_year == b.tm_year) snprintf(dst, n, "%s", T("Hoy"));
  else {
    time_t man = ag + 86400;
    struct tm c;
    localtime_r(&man, &c);
    if (a.tm_yday == c.tm_yday && a.tm_year == c.tm_year) snprintf(dst, n, "%s", T("Mañana"));
    else snprintf(dst, n, "%s", T(DIAS[a.tm_wday]));
  }
}

void ui_progresso(GfxRect r, float frac, float a) {
  if (frac < 0.0f) frac = 0.0f;
  if (frac > 1.0f) frac = 1.0f;
  ui_cor(r, 0.5f, 0xFFFFFF, 0.18f * a);
  if (frac > 0.0f) ui_cor((GfxRect){ r.x, r.y, fmaxf(r.h, r.w * frac), r.h }, 0.5f, UI_AZUL_CLARO, a);
}

void ui_foco(GfxRect r, float raio, float a) {
  gfx_anel_fora(r, raio, 4.0f, 4.0f, 1.0f, 1.0f, 1.0f, a);
}

void ui_marca(float x, float y, float lado, float a) {
  char cam[600];
  snprintf(cam, sizeof cam, "%s/tv_logo.png", dirArteUi);
  GLuint t = tex_obter_larg(cam, lado);
  if (t) gfx_rect((GfxRect){ x, y, lado, lado }, t, GFX_ARTE, 0, 0, 0, 0.22f, 1, 1, 1, a);
  else {
    ui_cor((GfxRect){ x, y, lado, lado }, 0.22f, UI_AZUL, a);
    ui_texto_centro(TXT_HEADLINE, "TV", x + lado * 0.5f, y + (lado - ui_altura(TXT_HEADLINE)) * 0.5f, UI_BRANCO, a);
  }
}

void ui_fundo(void) {
  ui_cor((GfxRect){ 0, 0, 1920, 1080 }, 0.0f, UI_FUNDO, 1.0f);
  gfx_rect((GfxRect){ 0, 0, 1920, 520 }, 0, GFX_VEU_CSS, 1.6f, 1.0f, 1.0f, 0.0f, 0.10f, 0.22f, 0.48f, 0.55f);
}

void ui_spinner(float cx, float cy, float raio, float a) {
  float t = (float)(SDL_GetTicks() % 1200) / 1200.0f;
  gfx_arco((GfxRect){ cx - raio, cy - raio, raio * 2.0f, raio * 2.0f }, 5.0f, t, 0.28f, 1.0f, 1.0f, 1.0f, a);
}
