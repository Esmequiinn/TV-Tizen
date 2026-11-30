static int boasFoco;
static int previaUltimo = -1;

#define G_X 80.0f
#define G_CANAL_W 360.0f
#define G_TOPO 520.0f
#define G_CAB_H 56.0f
#define G_LINHA 92.0f
#define G_LINHAS 5
#define G_SPAN 7200LL
#define G_FIM 1840.0f

static float gPps(void) { return (G_FIM - (G_X + G_CANAL_W + 16.0f)) / (float)G_SPAN; }

static const char *idiomaNome(int i) {
  return i == IDIOMA_EN ? "English" : i == IDIOMA_PT ? "Português" : "Español";
}

static void idiomaCiclar(void) {
  tvcfg.idioma = tvcfg.idioma == IDIOMA_ES ? IDIOMA_EN : tvcfg.idioma == IDIOMA_EN ? IDIOMA_PT : IDIOMA_ES;
  tvcfg_salvar();
}

static void boasEvento(SDL_Keycode k) {
  if (k == SDLK_UP || k == SDLK_DOWN || k == SDLK_LEFT || k == SDLK_RIGHT) boasFoco = !boasFoco;
  else if (k == SDLK_RETURN) {
    if (boasFoco == 0) abrirModal(0);
    else idiomaCiclar();
  } else if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) { confirmarSair = 1; confirmarFoco = 1; }
}

static void boasDesenhar(void) {
  const char *b[2];
  char lg[64];
  int i;
  ui_fundo();
  ui_marca(880, 170, 160, 1.0f);
  ui_texto_centro(TXT_PLR_TITULO, T("Te damos la bienvenida a TV"), 960, 380, UI_BRANCO, 1.0f);
  ui_bloco(TXT_DET_SIN, T("Para empezar, agrega la dirección de tu lista de canales (M3U). Puedes escribirla con el control, con un teclado o desde tu teléfono."),
           560, 470, 800, 40, 3, UI_CINZA, 1.0f);
  snprintf(lg, sizeof lg, "%s: %s", T("Idioma"), idiomaNome(tvcfg.idioma));
  b[0] = T("Agregar lista de canales");
  b[1] = lg;
  for (i = 0; i < 2; i++) {
    GfxRect r = { 960 - 260, 640 + (float)i * 100, 520, 80 };
    int f = boasFoco == i;
    ui_cor(r, 0.5f, f ? 0xFFFFFF : 0x1A2540, 1.0f);
    ui_texto_centro(TXT_CW_TITULO, b[i], 960, r.y + (r.h - ui_altura(TXT_CW_TITULO)) * 0.5f, f ? 0x0B1020 : UI_BRANCO, 1.0f);
  }
}

static void guiaGarantirVisivel(void) {
  const TvProg *p = tvguia_prog(gProg);
  long long base = agoraS / 1800 * 1800;
  if (p) {
    if (p->ini >= gIni + G_SPAN - 300) gIni = p->ini / 1800 * 1800;
    if (p->fim <= gIni + 60) gIni = p->ini / 1800 * 1800;
  }
  if (gIni < base - 4 * 3600) gIni = base - 4 * 3600;
  if (gIni > base + 28 * 3600) gIni = base + 28 * 3600;
}

static void guiaMoverCanal(int d) {
  if (!nFiltro) return;
  gSel += d;
  if (gSel < 0) gSel = 0;
  if (gSel >= nFiltro) gSel = nFiltro - 1;
  gProg = progAtual(filtro[gSel], gTempo);
  gMexeuEm = agoraTk;
}

static void guiaMoverProg(int d) {
  const TvLista *l = L();
  int e, p0, np, alvo = -1, i;
  long long base = agoraS / 1800 * 1800;
  if (!l || !nFiltro) return;
  e = l->canais[filtro[gSel]].epg;
  np = tvguia_progs(e, &p0);
  if (gProg >= 0) {
    alvo = gProg + d;
    if (alvo < p0 || alvo >= p0 + np) alvo = -1;
  } else if (np) {
    if (d > 0) { for (i = p0; i < p0 + np; i++) if (tvguia_prog(i)->ini > gTempo) { alvo = i; break; } }
    else { for (i = p0 + np - 1; i >= p0; i--) if (tvguia_prog(i)->fim <= gTempo) { alvo = i; break; } }
  }
  if (alvo >= 0) {
    const TvProg *p = tvguia_prog(alvo);
    if (p->fim <= base - 4 * 3600 || p->ini >= base + 30 * 3600) return;
    gProg = alvo;
    guiaGarantirVisivel();
    gTempo = p->ini > gIni ? p->ini + 1 : gIni + 1;
  } else {
    gIni += d * 1800;
    guiaGarantirVisivel();
    gTempo = gIni + 1;
    gProg = progAtual(filtro[gSel], gTempo);
  }
}

static void inicioAtualizar(float dt) {
  (void)dt;
  if (!nFiltro) return;
  if (!gIni) {
    gIni = agoraS / 1800 * 1800;
    gTempo = agoraS;
    if (gSel >= nFiltro) gSel = 0;
    gProg = progAtual(filtro[gSel], gTempo);
  }
  if (gSel >= nFiltro) gSel = nFiltro - 1;
  if (gSel < gTopo) gTopo = gSel;
  if (gSel >= gTopo + G_LINHAS) gTopo = gSel - G_LINHAS + 1;
  if (gTopo < 0) gTopo = 0;
  gTopoAnim += ((float)gTopo - gTopoAnim) * fminf(1.0f, dt * 16.0f);
  if (fabsf((float)gTopo - gTopoAnim) < 0.01f) gTopoAnim = (float)gTopo;
  if (naGuia() && modal < 0 && modoVideo == MV_NADA && !retomarVideo && previaUltimo < 0) {
    int c = canal >= 0 ? canal : tvlista_canal_por_chave(tvcfg.ultimo);
    if (c < 0) c = filtro[gSel];
    previaUltimo = c;
    tocarCanal(c, c == canal ? opcao : 0, MV_PREVIA);
  }
  if (!naGuia()) previaUltimo = -1;
}

static void sairDaGuia(void) {
  pararVideo();
  previaUltimo = -1;
  if (nFil) { zona = ZONA_FILEIRAS; filFoco = nFil - 1; }
  else zona = ZONA_TOPO;
}

static void entrarNaGuia(void) {
  int c = canal >= 0 ? canal : tvlista_canal_por_chave(tvcfg.ultimo);
  zona = ZONA_GUIA;
  if (!nFiltro) return;
  if (c >= 0) {
    guiaFocarCanal(c);
    gMexeuEm = agoraTk;
    return;
  }
  if (gSel >= nFiltro) gSel = 0;
  gTempo = agoraS;
  gIni = agoraS / 1800 * 1800;
  gProg = progAtual(filtro[gSel], gTempo);
  gMexeuEm = agoraTk;
}

static void cartaoAtivar(Cartao *c) {
  if (!c) return;
  if (c->tipo == FI_FUTEBOL && c->ini > agoraS) { avisoAlternar(c->canal, c->prog); return; }
  irPlayer(c->canal, 0);
}

static void inicioEvento(SDL_Keycode k) {
  if (!L()) {
    if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) { confirmarSair = 1; confirmarFoco = 1; }
    else if (k == SDLK_RETURN || k == SDLK_UP) { tela = TELA_AJUSTES; ajSel = 0; }
    return;
  }
  if (zona == ZONA_FILEIRAS && !nFil) zona = ZONA_GUIA;
  if (zona == ZONA_TOPO) {
    if (k == SDLK_DOWN) { if (nFil) { zona = ZONA_FILEIRAS; filFoco = 0; } else entrarNaGuia(); }
    else if (k == SDLK_RETURN) { tela = TELA_AJUSTES; ajSel = 0; }
    else if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) { confirmarSair = 1; confirmarFoco = 1; }
    return;
  }
  if (zona == ZONA_FILEIRAS && nFil) {
    int f = filOrdem[filFoco], n = filTamanho(f);
    if (k == SDLK_LEFT && filSel[f] > 0) filSel[f]--;
    else if (k == SDLK_RIGHT && filSel[f] < n - 1) filSel[f]++;
    else if (k == SDLK_UP) { if (filFoco > 0) filFoco--; else zona = ZONA_TOPO; }
    else if (k == SDLK_DOWN) { if (filFoco < nFil - 1) filFoco++; else entrarNaGuia(); }
    else if (k == SDLK_RETURN && n) cartaoAtivar(filCartao(f, filSel[f]));
    else if (k == K_A && n && f == FI_FUTEBOL) { Cartao *c = filCartao(f, filSel[f]); avisoAlternar(c->canal, c->prog); }
    else if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) { confirmarSair = 1; confirmarFoco = 1; }
    if (filSel[f] >= n) filSel[f] = n ? n - 1 : 0;
    return;
  }
  if (zona == ZONA_GUIA) {
    const TvProg *p = tvguia_prog(gProg);
    if (k == SDLK_UP) { if (gSel > 0) guiaMoverCanal(-1); else sairDaGuia(); }
    else if (k == SDLK_DOWN) guiaMoverCanal(1);
    else if (k == K_CHUP || k == SDLK_PAGEUP) guiaMoverCanal(-G_LINHAS);
    else if (k == K_CHDN || k == SDLK_PAGEDOWN) guiaMoverCanal(G_LINHAS);
    else if (k == SDLK_LEFT) guiaMoverProg(-1);
    else if (k == SDLK_RIGHT) guiaMoverProg(1);
    else if (k == K_D || k == K_B) { mudarGrupo(k == K_D ? 1 : -1); gSel = 0; gTopo = 0; gTopoAnim = 0; gProg = nFiltro ? progAtual(filtro[0], gTempo) : -1; gMexeuEm = agoraTk; }
    else if (k == K_A && p) avisoAlternar(filtro[gSel], gProg);
    else if (k == K_C && nFiltro) {
      alternarFavorito(filtro[gSel]);
      if (gSel >= nFiltro) gSel = nFiltro ? nFiltro - 1 : 0;
      gProg = nFiltro ? progAtual(filtro[gSel], gTempo) : -1;
    }
    else if (k == SDLK_RETURN && nFiltro) {
      int c = filtro[gSel];
      if (p && p->ini > agoraS) avisoAlternar(c, gProg);
      else if (c == canal && modoVideo == MV_PREVIA && !semSinal) irPlayer(c, opcao);
      else {
        previaUltimo = c;
        tocarCanal(c, 0, MV_PREVIA);
      }
    } else if (k == K_LISTA && nFiltro) { irPlayer(filtro[gSel], 0); listaAberta = 1; listaSel = gSel; }
    else if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) {
      if (nFil) sairDaGuia();
      else { confirmarSair = 1; confirmarFoco = 1; }
    }
  }
}

static void desenharCabecalho(float a) {
  char h[32], d[64];
  float x;
  GfxRect aj;
  ui_marca(80, 40, 64, a);
  ui_hora(agoraS, h, sizeof h);
  {
    static const char *const DIAS[] = { "Domingo", "Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado" };
    time_t tt = (time_t)agoraS;
    struct tm tmv;
    localtime_r(&tt, &tmv);
    snprintf(d, sizeof d, "%s %d", T(DIAS[tmv.tm_wday]), tmv.tm_mday);
  }
  x = ui_texto_dir(TXT_HEADLINE, h, 1840, 46, UI_BRANCO, a);
  ui_texto_dir(TXT_CAPTION, d, 1840 - x - 20, 60, UI_CINZA, a);
  aj = (GfxRect){ 168, 46, ui_largura(TXT_BODY, T("Ajustes")) + 80, 52 };
  ui_cor(aj, 0.5f, zona == ZONA_TOPO ? 0xFFFFFF : 0x1A2540, a);
  gfx_icone((GfxRect){ aj.x + 18, aj.y + 13, 26, 26 }, "aj_settings-2", zona == ZONA_TOPO ? 0.05f : 1.0f, zona == ZONA_TOPO ? 0.07f : 1.0f,
            zona == ZONA_TOPO ? 0.12f : 1.0f, a);
  ui_texto(TXT_BODY, T("Ajustes"), aj.x + 54, aj.y + (aj.h - ui_altura(TXT_BODY)) * 0.5f, zona == ZONA_TOPO ? 0x0B1020 : UI_BRANCO, a);
}

static void tempoRelativo(long long quando, char *dst, size_t n) {
  long long d = agoraS - quando;
  if (d < 3600) snprintf(dst, n, T("hace %d min"), (int)(d / 60 > 0 ? d / 60 : 1));
  else if (d < 86400) snprintf(dst, n, T("hace %d h"), (int)(d / 3600));
  else snprintf(dst, n, T("hace %d días"), (int)(d / 86400));
}

static void cartaoFundo(GfxRect r, float a) {
  char cam[600];
  snprintf(cam, sizeof cam, "%s/tv_card.png", dirArte);
  if (!ui_imagem(r, cam, 0.06f, a)) ui_cor(r, 0.06f, 0x1A2540, a);
}

static void desenharCartaoRecente(Cartao *c, GfxRect r, int foco, float a) {
  const char *poster = NULL, *fundoUrl = NULL;
  const char *logo = tvlista_canal_logo(c->canal);
  char sub[300], rel[64];
  int temArte = 0;
  tvtmdb_arte(c->titulo, &poster, &fundoUrl);
  cartaoFundo(r, a);
  if (fundoUrl) temArte = ui_imagem(r, fundoUrl, 0.06f, a);
  if (!temArte && c->icone[0]) temArte = ui_imagem(r, c->icone, 0.06f, a);
  if (!temArte && poster) {
    GfxRect pr = { r.x + r.w - 150 - 18, r.y + 14, 132, 198 };
    temArte = ui_imagem(pr, poster, 0.06f, a);
    ui_logo(logo, c->canalNome, (GfxRect){ r.x + 28, r.y + 60, 190, 100 }, a);
  }
  if (!temArte) ui_logo(logo, c->canalNome, (GfxRect){ r.x + 90, r.y + 50, r.w - 180, r.h - 100 }, a);
  else if (!poster || fundoUrl || c->icone[0]) {
    gfx_veu_css((GfxRect){ r.x, r.y + r.h * 0.45f, r.w, r.h * 0.55f }, 0, 1.4f, 1.0f, 0.75f * a);
    ui_logo(logo, c->canalNome, (GfxRect){ r.x + 18, r.y + r.h - 60, 84, 44 }, a);
  }
  if (foco) ui_foco(r, 0.06f, a);
  ui_texto_corta(TXT_CW_TITULO, c->titulo, r.x + 4, r.y + r.h + 18, r.w - 8, UI_BRANCO, a);
  tempoRelativo(c->quando, rel, sizeof rel);
  snprintf(sub, sizeof sub, "%s · %s", c->canalNome, rel);
  ui_texto_corta(TXT_CW_META, sub, r.x + 4, r.y + r.h + 56, r.w - 8, UI_CINZA, a);
}

static void desenharCartaoFutebol(Cartao *c, GfxRect r, int foco, float a) {
  char cam[600], h[64], dia[32], sub[300];
  int vivo = c->ini <= agoraS;
  const char *logo = tvlista_canal_logo(c->canal);
  float x;
  snprintf(cam, sizeof cam, "%s/tv_futbol.png", dirArte);
  if (!ui_imagem(r, cam, 0.06f, a)) ui_cor(r, 0.06f, 0x0F3B2A, a);
  if (vivo) {
    float w = ui_largura(TXT_G20B, T("EN VIVO")) + 28;
    ui_cor((GfxRect){ r.x + 18, r.y + 18, w, 36 }, 0.5f, UI_VERMELHO, a);
    ui_texto(TXT_G20B, T("EN VIVO"), r.x + 32, r.y + 18 + (36 - ui_altura(TXT_G20B)) * 0.5f, UI_BRANCO, a);
  } else {
    float w;
    ui_hora(c->ini, h, sizeof h);
    ui_dia(c->ini, dia, sizeof dia);
    snprintf(sub, sizeof sub, "%s %s", dia, h);
    w = ui_largura(TXT_G20B, sub) + 28;
    ui_cor((GfxRect){ r.x + 18, r.y + 18, w, 36 }, 0.5f, 0x000000, 0.55f * a);
    ui_texto(TXT_G20B, sub, r.x + 32, r.y + 18 + (36 - ui_altura(TXT_G20B)) * 0.5f, UI_BRANCO, a);
    if (avisoMarcado(c->canal, c->prog)) gfx_icone((GfxRect){ r.x + r.w - 50, r.y + 22, 28, 28 }, "aj_bell", 1, 1, 1, a);
  }
  ui_bloco(TXT_G28B, c->titulo, r.x + 22, r.y + 74, r.w - 44, 34, 2, UI_BRANCO, a);
  ui_logo(logo, c->canalNome, (GfxRect){ r.x + 20, r.y + r.h - 58, 76, 42 }, a);
  x = ui_texto_corta(TXT_CAPTION, c->canalNome, r.x + 108, r.y + r.h - 50, r.w - 180, 0xDCE6F5, a);
  if (c->extras) {
    snprintf(sub, sizeof sub, "+%d", c->extras);
    ui_texto(TXT_CAPTION, sub, r.x + 116 + x, r.y + r.h - 50, UI_CINZA, a);
  }
  if (vivo && c->fim > c->ini) ui_progresso((GfxRect){ r.x + 20, r.y + r.h - 10, r.w - 40, 4 }, (float)(agoraS - c->ini) / (float)(c->fim - c->ini), a);
  if (foco) ui_foco(r, 0.06f, a);
  {
    const TvProg *p = tvguia_prog(c->prog);
    const char *liga = p ? tvguia_str(p->sub) : "";
    if (!liga[0] && p) {
      const char *barra;
      liga = tvguia_str(p->cat);
      while ((barra = strchr(liga, '|'))) liga = barra + 1;
    }
    ui_hora_faixa(c->ini, c->fim, h, sizeof h);
    ui_texto_corta(TXT_CW_TITULO, liga[0] ? liga : T("Fútbol"), r.x + 4, r.y + r.h + 18, r.w - 8, UI_BRANCO, a);
    snprintf(sub, sizeof sub, "%s · %s", h, c->canalNome);
    ui_texto_corta(TXT_CW_META, sub, r.x + 4, r.y + r.h + 56, r.w - 8, UI_CINZA, a);
  }
}

static void desenharFileiras(void) {
  float y = 170.0f - rolagemInicio;
  int i, j;
  for (i = 0; i < nFil; i++) {
    int f = filOrdem[i], n = filTamanho(f), sel = filSel[f];
    int focoFil = zona == ZONA_FILEIRAS && filFoco == i;
    const char *titulo = f == FI_RECENTES ? T("Visto recientemente") : T("Fútbol en vivo y próximo");
    float passo = 432.0f, alvo;
    ui_texto(TXT_ROW_TITULO, titulo, 80, y, focoFil ? UI_BRANCO : 0xC9D3E3, 1.0f);
    alvo = sel > 2 ? (float)(sel - 2) * passo : 0.0f;
    if (n > 4 && alvo > (float)(n - 4) * passo + 40) alvo = (float)(n - 4) * passo + 40;
    if (alvo < 0) alvo = 0;
    filRolarAlvo[f] = alvo;
    gfx_recorte(0, y + 40, 1920, 400);
    for (j = 0; j < n; j++) {
      GfxRect r = { 80 + (float)j * passo - filRolar[f], y + 56, 400, 225 };
      if (r.x > 1920 || r.x + r.w < 0) continue;
      if (f == FI_RECENTES) desenharCartaoRecente(filCartao(f, j), r, focoFil && j == sel, 1.0f);
      else desenharCartaoFutebol(filCartao(f, j), r, focoFil && j == sel, 1.0f);
    }
    gfx_sem_recorte();
    y += 412.0f;
  }
  if (y < 1000) {
    ui_texto(TXT_ROW_TITULO, T("Guía de programación"), 80, y, 0xC9D3E3, 1.0f);
    ui_texto(TXT_CAPTION, T("Baja para ver qué hay en tus canales"), 80, y + 46, UI_APAGADO, 1.0f);
  } else {
    gfx_veu_css((GfxRect){ 0, 960, 1920, 120 }, 0, 1.2f, 1.0f, 0.9f);
    ui_texto_centro(TXT_CAPTION, T("▼  Guía de programación"), 960, 1030, UI_CINZA, 1.0f);
  }
}

static void desenharEstadoLista(void) {
  int st = tvlista_estado();
  char b[256];
  if (st == TVL_LOCAL || st == TVL_REDE) {
    ui_spinner(960, 500, 34, 1.0f);
    if (st == TVL_REDE && tvlista_bytes() > 0) snprintf(b, sizeof b, T("Descargando lista… %.1f MB"), (double)tvlista_bytes() / 1048576.0);
    else snprintf(b, sizeof b, "%s", T("Cargando canales…"));
    ui_texto_centro(TXT_CW_TITULO, b, 960, 570, UI_CINZA, 1.0f);
  } else {
    ui_texto_centro(TXT_HEADLINE, T("No se pudo cargar la lista"), 960, 430, UI_BRANCO, 1.0f);
    ui_texto_centro(TXT_CAPTION, tvlista_erro()[0] ? T(tvlista_erro()) : T("Revisa la dirección en Ajustes"), 960, 494, UI_CINZA, 1.0f);
    {
      GfxRect r = { 960 - 200, 560, 400, 76 };
      ui_cor(r, 0.5f, 0xFFFFFF, 1.0f);
      ui_texto_centro(TXT_BODY, T("Abrir ajustes"), 960, r.y + (r.h - ui_altura(TXT_BODY)) * 0.5f, 0x0B1020, 1.0f);
    }
  }
}

static void desenharPreviaInfo(void) {
  const TvLista *l = L();
  int c, num;
  const TvProg *p;
  char b[300], hf[64], dia[32];
  float x = 900, y = 60, tw = 940;
  const char *poster = NULL;
  if (!l || !nFiltro) return;
  c = filtro[gSel];
  num = numeroDe(c);
  p = tvguia_prog(gProg);
  ui_cor((GfxRect){ janelaPrevia.x - 2, janelaPrevia.y - 2, janelaPrevia.w + 4, janelaPrevia.h + 4 }, 0.04f, 0x000000, 1.0f);
  if (modoVideo == MV_PREVIA && canal >= 0 && !semSinal) {
    gfx_furo_raio(janelaPrevia, 0.04f);
    if (!prontoEm) ui_spinner(janelaPrevia.x + janelaPrevia.w * 0.5f, janelaPrevia.y + janelaPrevia.h * 0.5f, 30, 1.0f);
    if (canal != c) {
      float w;
      snprintf(b, sizeof b, "%d  ·  %s", numeroDe(canal), TV_S(l, l->canais[canal].nome));
      w = fminf(ui_largura(TXT_G22M, b), janelaPrevia.w - 80) + 40;
      ui_cor((GfxRect){ janelaPrevia.x + 16, janelaPrevia.y + janelaPrevia.h - 58, w, 42 }, 0.5f, 0x000000, 0.7f);
      ui_texto_corta(TXT_G22M, b, janelaPrevia.x + 36, janelaPrevia.y + janelaPrevia.h - 58 + (42 - ui_altura(TXT_G22M)) * 0.5f, janelaPrevia.w - 80, UI_BRANCO, 1.0f);
    }
  } else {
    int pc = canal >= 0 ? canal : c;
    ui_cor(janelaPrevia, 0.04f, 0x0E1628, 1.0f);
    ui_logo(TV_S(l, l->canais[pc].logo), TV_S(l, l->canais[pc].nome),
            (GfxRect){ janelaPrevia.x + 214, janelaPrevia.y + 110, 340, 200 }, 0.8f);
    if (semSinal) ui_texto_centro(TXT_CAPTION, T("Sin señal en este canal"), janelaPrevia.x + janelaPrevia.w * 0.5f, janelaPrevia.y + janelaPrevia.h - 60, UI_CINZA, 1.0f);
  }
  if (p) {
    const char *fundo = NULL;
    if (!p->futebol) tvtmdb_arte(tvguia_str(p->titulo), &poster, &fundo);
    if (!poster && tvguia_str(p->icone)[0]) poster = tvguia_str(p->icone);
    if (poster) {
      GfxRect pr = { 1620, 56, 220, 330 };
      if (ui_imagem(pr, poster, 0.05f, 1.0f)) tw = 690;
    }
  }
  ui_logo(TV_S(l, l->canais[c].logo), TV_S(l, l->canais[c].nome), (GfxRect){ x, y, 110, 62 }, 1.0f);
  snprintf(b, sizeof b, "%d  ·  %s", num, TV_S(l, l->canais[c].nome));
  ui_texto_corta(TXT_CW_TITULO, b, x + 130, y + 14, tw - 140, 0xDCE6F5, 1.0f);
  y += 92;
  if (p) {
    ui_texto_corta(TXT_TITULO3, tvguia_str(p->titulo), x, y, tw, UI_BRANCO, 1.0f);
    y += 70;
    ui_hora_faixa(p->ini, p->fim, hf, sizeof hf);
    ui_dia(p->ini, dia, sizeof dia);
    if (p->ini <= agoraS && p->fim > agoraS)
      snprintf(b, sizeof b, T("%s · %s · quedan %d min"), dia, hf, (int)((p->fim - agoraS + 59) / 60));
    else snprintf(b, sizeof b, "%s · %s", dia, hf);
    {
      float w = ui_texto_corta(TXT_DET_META, b, x, y, tw, UI_CINZA, 1.0f);
      if (avisoMarcado(c, gProg)) gfx_icone((GfxRect){ x + w + 16, y + 1, 28, 28 }, "aj_bell", 0.48f, 0.77f, 1.0f, 1.0f);
      if (p->futebol) ui_texto(TXT_G20B, T("FÚTBOL"), x + w + (avisoMarcado(c, gProg) ? 60 : 18), y + 3, 0x6EE7A8, 1.0f);
    }
    y += 44;
    if (p->ini <= agoraS && p->fim > agoraS) {
      ui_progresso((GfxRect){ x, y, 420, 6 }, (float)(agoraS - p->ini) / (float)(p->fim - p->ini), 1.0f);
      y += 26;
    }
    if (tvguia_str(p->sub)[0]) { ui_texto_corta(TXT_G22M, tvguia_str(p->sub), x, y, tw, 0xDCE6F5, 1.0f); y += 36; }
    ui_bloco(TXT_CAPTION, tvguia_str(p->desc), x, y, tw, 31, tvguia_str(p->sub)[0] ? 3 : 4, UI_CINZA, 1.0f);
  } else {
    ui_texto_corta(TXT_TITULO3, TV_S(l, l->canais[c].nome), x, y, tw, UI_BRANCO, 1.0f);
    ui_texto(TXT_DET_META, l->canais[c].epg >= 0 ? T("Sin programación en este horario") : T("Sin guía para este canal"), x, y + 70, UI_CINZA, 1.0f);
  }
  {
    int t[4];
    const char *r[4];
    int n = 0;
    if (p && p->ini > agoraS) { t[n] = UI_K_OK; r[n++] = T("Avisarme"); }
    else if (c == canal && modoVideo == MV_PREVIA && !semSinal) { t[n] = UI_K_OK; r[n++] = T("Pantalla completa"); }
    else { t[n] = UI_K_OK; r[n++] = T("Ver"); }
    t[n] = UI_K_C; r[n++] = T("Favorito");
    t[n] = UI_K_D; r[n++] = T("Grupo");
    if (!(c == canal && modoVideo == MV_PREVIA)) { t[n] = UI_K_GUIDE; r[n++] = T("Pantalla completa"); }
    ui_teclas(1840, 448, t, r, n, 0.9f);
  }
}

static void desenharGuia(void) {
  const TvLista *l = L();
  float pps = gPps(), gx = G_X + G_CANAL_W + 16.0f, y0 = G_TOPO + G_CAB_H + 8.0f;
  int i;
  long long t;
  char h[32];
  if (!l) return;
  desenharPreviaInfo();
  {
    GfxRect chip = { G_X, G_TOPO + 4, G_CANAL_W, 46 };
    char b[260];
    ui_cor(chip, 0.5f, 0x1A2540, 1.0f);
    snprintf(b, sizeof b, "%s (%d)", grupoNome(grupoSel), nFiltro);
    ui_texto_corta(TXT_G22M, b, chip.x + 20, chip.y + (chip.h - ui_altura(TXT_G22M)) * 0.5f, chip.w - 80, UI_BRANCO, 1.0f);
    ui_tecla(chip.x + chip.w - 46, chip.y + 6, UI_K_D, NULL, 1.0f);
  }
  for (t = gIni; t < gIni + G_SPAN; t += 1800) {
    float x = gx + (float)(t - gIni) * pps;
    ui_hora(t, h, sizeof h);
    ui_texto(TXT_G22M, h, x + 8, G_TOPO + 14, UI_CINZA, 1.0f);
    ui_cor((GfxRect){ x, G_TOPO + 10, 2, 34 }, 0.0f, 0xFFFFFF, 0.12f);
  }
  if (!nFiltro) {
    ui_texto(TXT_BODY, grupoSel == -2 ? T("Aún no tienes favoritos. Agrega un canal con el botón amarillo (C).") : T("No hay canales en este grupo"), G_X, y0 + 40, UI_CINZA, 1.0f);
    return;
  }
  gfx_recorte(0, y0 - 4, 1920, 1080 - y0 + 4);
  for (i = (int)gTopoAnim; i < nFiltro && i < (int)gTopoAnim + G_LINHAS + 1; i++) {
    int c = filtro[i], foco = i == gSel, e = l->canais[c].epg, p0, np, k;
    float y = y0 + ((float)i - gTopoAnim) * G_LINHA;
    GfxRect cc = { G_X, y, G_CANAL_W, G_LINHA - 8 };
    char num[16];
    ui_cor(cc, 0.12f, foco ? 0x22304F : 0x101829, 1.0f);
    snprintf(num, sizeof num, "%d", numeroDe(c));
    ui_texto(TXT_G22M, num, cc.x + 16, cc.y + (cc.h - ui_altura(TXT_G22M)) * 0.5f, foco ? UI_BRANCO : UI_APAGADO, 1.0f);
    ui_logo(TV_S(l, l->canais[c].logo), TV_S(l, l->canais[c].nome), (GfxRect){ cc.x + 76, cc.y + 12, 100, cc.h - 24 }, 1.0f);
    {
      float nx = cc.x + 190, nw = cc.w - 204;
      if (tvcfg_favorito(TV_S(l, l->canais[c].chave))) {
        float sw = ui_texto(TXT_G22M, "★", nx, cc.y + (cc.h - ui_altura(TXT_G22M)) * 0.5f, 0xF5C542, 1.0f);
        nx += sw + 8; nw -= sw + 8;
      }
      ui_texto_corta(TXT_G22M, TV_S(l, l->canais[c].nome), nx, cc.y + (cc.h - ui_altura(TXT_G22M)) * 0.5f, nw, foco ? UI_BRANCO : 0xC9D3E3, 1.0f);
    }
    if (canal == c && modoVideo != MV_NADA) ui_cor((GfxRect){ cc.x, cc.y + 14, 5, cc.h - 28 }, 0.5f, UI_AZUL_CLARO, 1.0f);
    np = tvguia_progs(e, &p0);
    if (!np) {
      GfxRect pr = { gx, y, G_FIM - gx, G_LINHA - 8 };
      int f = foco;
      ui_cor(pr, 0.12f, f ? 0xFFFFFF : 0x101829, 1.0f);
      ui_texto(TXT_BODY, e >= 0 ? T("Sin programación") : T("Sin guía"), pr.x + 20, pr.y + (pr.h - ui_altura(TXT_BODY)) * 0.5f, f ? 0x0B1020 : UI_APAGADO, 1.0f);
      continue;
    }
    for (k = p0; k < p0 + np; k++) {
      const TvProg *p = tvguia_prog(k);
      float x0, x1;
      int f = foco && k == gProg, vivo;
      GfxRect pr;
      if (p->fim <= gIni || p->ini >= gIni + G_SPAN) continue;
      x0 = gx + (float)((p->ini > gIni ? p->ini : gIni) - gIni) * pps;
      x1 = gx + (float)((p->fim < gIni + G_SPAN ? p->fim : gIni + G_SPAN) - gIni) * pps;
      if (x1 - x0 < 6) continue;
      pr = (GfxRect){ x0 + 3, y, x1 - x0 - 6, G_LINHA - 8 };
      vivo = p->ini <= agoraS && p->fim > agoraS;
      ui_cor(pr, 0.12f, f ? 0xFFFFFF : vivo ? 0x1A2540 : 0x121B30, 1.0f);
      if (pr.w > 40) {
        float tx = pr.x + 16, tw = pr.w - 28;
        if (avisoMarcado(c, k) && tw > 60) {
          gfx_icone((GfxRect){ tx, pr.y + 16, 24, 24 }, "aj_bell", f ? 0.1f : 0.48f, f ? 0.2f : 0.77f, f ? 0.4f : 1.0f, 1.0f);
          tx += 32; tw -= 32;
        }
        ui_texto_corta(TXT_BODY, tvguia_str(p->titulo), tx, pr.y + 14, tw, f ? 0x0B1020 : UI_BRANCO, 1.0f);
        if (pr.w > 150) {
          char hf[64];
          ui_hora_faixa(p->ini, p->fim, hf, sizeof hf);
          ui_texto_corta(TXT_CAPTION2, hf, pr.x + 16, pr.y + 48, pr.w - 28, f ? 0x3A4660 : UI_APAGADO, 1.0f);
        }
      }
      if (p->futebol && pr.w > 30) ui_cor((GfxRect){ pr.x + pr.w - 14, pr.y + 10, 6, 6 }, 0.5f, 0x6EE7A8, 1.0f);
    }
  }
  gfx_sem_recorte();
  if (agoraS >= gIni && agoraS < gIni + G_SPAN) {
    float x = gx + (float)(agoraS - gIni) * pps;
    ui_cor((GfxRect){ x - 1, G_TOPO + 44, 3, 1080 - G_TOPO - 44 }, 0.0f, UI_AZUL_CLARO, 0.9f);
    ui_cor((GfxRect){ x - 6, G_TOPO + 38, 12, 12 }, 0.5f, UI_AZUL_CLARO, 1.0f);
  }
  gfx_veu_css((GfxRect){ 0, 1020, 1920, 60 }, 0, 1.0f, 1.0f, 0.7f);
}

static void inicioDesenhar(void) {
  ui_fundo();
  if (!L()) {
    desenharCabecalho(1.0f);
    desenharEstadoLista();
    return;
  }
  if (naGuia()) desenharGuia();
  else {
    desenharCabecalho(1.0f);
    desenharFileiras();
    if (tvguia_estado() == TVG_REDE) {
      char b[96];
      snprintf(b, sizeof b, T("Actualizando guía… %.1f MB"), (double)tvguia_bytes() / 1048576.0);
      ui_texto_dir(TXT_CAPTION2, b, 1840, 108, UI_APAGADO, 1.0f);
    }
  }
}
