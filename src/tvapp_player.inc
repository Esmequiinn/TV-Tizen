#define LST_W 720.0f
#define LST_LINHA 100.0f
#define LST_TOPO 150.0f
#define LST_N 8

static void playerAtualizar(float dt) {
  (void)dt;
  if (listaAberta) {
    if (listaSel >= nFiltro) listaSel = nFiltro ? nFiltro - 1 : 0;
    if (listaSel < listaTopo) listaTopo = listaSel;
    if (listaSel >= listaTopo + LST_N) listaTopo = listaSel - LST_N + 1;
    if (listaTopo < 0) listaTopo = 0;
    if (agoraTk - listaMexeuEm > 20000) listaAberta = 0;
  }
  if (barraOffset == 0 && !barraInfo && barraAte && agoraTk > barraAte) barraAte = 0;
}

static void abrirLista(void) {
  int pos;
  listaAberta = 1;
  barraAte = 0;
  listaMexeuEm = agoraTk;
  pos = posNoFiltro(canal);
  if (pos < 0 && grupoSel >= 0) { grupoSel = -1; reconstruirFiltro(); pos = posNoFiltro(canal); }
  listaSel = pos < 0 ? 0 : pos;
  listaTopo = listaSel - 3;
  if (listaTopo < 0) listaTopo = 0;
}

static int barraProg(void) {
  const TvLista *l = L();
  int e, p0, np, p;
  if (!l || canal < 0) return -1;
  e = l->canais[canal].epg;
  np = tvguia_progs(e, &p0);
  if (!np) return -1;
  p = tvguia_prog_em(e, agoraS);
  if (p < 0) {
    int i;
    p = p0 + np - 1;
    for (i = p0; i < p0 + np; i++) if (tvguia_prog(i)->ini > agoraS) { p = i; break; }
  }
  p += barraOffset;
  if (p < p0) { barraOffset += p0 - p; p = p0; }
  if (p >= p0 + np) { barraOffset -= p - (p0 + np - 1); p = p0 + np - 1; }
  return p;
}

static void listaEvento(SDL_Keycode k) {
  listaMexeuEm = agoraTk;
  if (k == SDLK_UP) { if (listaSel > 0) listaSel--; else listaSel = nFiltro - 1; }
  else if (k == SDLK_DOWN) { if (listaSel < nFiltro - 1) listaSel++; else listaSel = 0; }
  else if (k == K_CHUP || k == SDLK_PAGEUP) { listaSel -= LST_N; if (listaSel < 0) listaSel = 0; }
  else if (k == K_CHDN || k == SDLK_PAGEDOWN) { listaSel += LST_N; if (listaSel >= nFiltro) listaSel = nFiltro - 1; }
  else if (k == SDLK_LEFT || k == SDLK_RIGHT || k == K_D) {
    mudarGrupo(k == SDLK_LEFT ? -1 : 1);
    listaSel = 0;
    listaTopo = 0;
  } else if (k == SDLK_RETURN && nFiltro) {
    int c = filtro[listaSel];
    if (c == canal && !semSinal) listaAberta = 0;
    else tocarCanal(c, 0, MV_CHEIO);
  } else if (k == K_C && nFiltro) {
    alternarFavorito(filtro[listaSel]);
    if (listaSel >= nFiltro) listaSel = nFiltro ? nFiltro - 1 : 0;
  } else if (k == SDLK_AC_BACK || k == SDLK_ESCAPE || k == K_LISTA) listaAberta = 0;
  else if (k == K_GUIA) { listaAberta = 0; irInicio(1); }
}

static void playerEvento(SDL_Keycode k) {
  const TvProg *p;
  if (listaAberta) { listaEvento(k); return; }
  if (k == SDLK_RETURN) {
    Uint32 antes = okEm;
    okEm = agoraTk;
    if (antes && agoraTk - antes < 420) { okEm = 0; abrirLista(); return; }
    if (semSinal) { tocarCanal(canal, opcao, MV_CHEIO); return; }
    if (!barraAte) { barraAte = agoraTk + 6000; barraOffset = 0; barraInfo = 0; return; }
    if (barraOffset) { barraOffset = 0; barraAte = agoraTk + 5000; return; }
    barraAte = 0;
    barraInfo = 0;
    return;
  }
  if (k == K_LISTA) { abrirLista(); return; }
  if (k == SDLK_LEFT || k == SDLK_RIGHT) {
    if (!barraAte) { barraAte = agoraTk + 6000; barraOffset = 0; }
    barraOffset += k == SDLK_RIGHT ? 1 : -1;
    barraProg();
    barraAte = agoraTk + 8000;
    return;
  }
  if (k == SDLK_UP || k == K_CHUP || k == SDLK_PAGEUP) { zap(1); return; }
  if (k == SDLK_DOWN || k == K_CHDN || k == SDLK_PAGEDOWN) { zap(-1); return; }
  if (k == K_RW) { mudarOpcao(-1); return; }
  if (k == K_FF) { mudarOpcao(1); return; }
  if (k == K_B) { ciclarAspecto(); return; }
  if (k == K_C) { alternarFavorito(canal); if (barraAte) barraAte = agoraTk + 6000; return; }
  if (k == K_INFO || k == K_D) {
    barraInfo = !(barraAte && barraInfo);
    barraAte = agoraTk + 10000;
    return;
  }
  if (k == K_A) {
    int pr = barraProg();
    p = tvguia_prog(pr);
    if (p && p->ini > agoraS) avisoAlternar(canal, pr);
    else if (p) toast(T("Elige un programa que no haya empezado con ◀ ▶"));
    return;
  }
  if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) {
    if (barraAte) { barraAte = 0; barraInfo = 0; barraOffset = 0; return; }
    irInicio(1);
  }
}

static void desenharLista(void) {
  const TvLista *l = L();
  int i;
  char b[260];
  if (!l) return;
  gfx_veu_css((GfxRect){ 0, 0, LST_W + 260, 1080 }, 2, 1.6f, 1.0f, 0.96f);
  ui_cor((GfxRect){ 0, 0, LST_W, 1080 }, 0.0f, 0x070C18, 0.9f);
  ui_texto(TXT_G22M, T("Canales"), 60, 50, UI_APAGADO, 1.0f);
  snprintf(b, sizeof b, "%s", grupoNome(grupoSel));
  ui_texto(TXT_HEADLINE, "◀", 60, 82, UI_CINZA, 1.0f);
  ui_texto_corta(TXT_HEADLINE, b, 104, 82, LST_W - 220, UI_BRANCO, 1.0f);
  ui_texto(TXT_HEADLINE, "▶", 104 + fminf(ui_largura(TXT_HEADLINE, b), LST_W - 220) + 16, 82, UI_CINZA, 1.0f);
  snprintf(b, sizeof b, "%d", nFiltro);
  ui_texto_dir(TXT_G22M, b, LST_W - 40, 96, UI_APAGADO, 1.0f);
  if (!nFiltro) ui_bloco(TXT_BODY, grupoSel == -2 ? T("Aún no tienes favoritos. Agrega un canal con el botón amarillo (C).") : T("No hay canales en este grupo"), 60, LST_TOPO + 20, LST_W - 120, 34, 3, UI_CINZA, 1.0f);
  for (i = listaTopo; i < nFiltro && i < listaTopo + LST_N; i++) {
    int c = filtro[i], f = i == listaSel, pr = progAtual(c, agoraS);
    const TvProg *p = tvguia_prog(pr);
    GfxRect r = { 40, LST_TOPO + (float)(i - listaTopo) * LST_LINHA, LST_W - 80, LST_LINHA - 8 };
    char num[16];
    if (f) ui_cor(r, 0.14f, 0xFFFFFF, 1.0f);
    snprintf(num, sizeof num, "%d", numeroDe(c));
    ui_texto(TXT_G22M, num, r.x + 18, r.y + (r.h - ui_altura(TXT_G22M)) * 0.5f, f ? 0x3A4660 : UI_APAGADO, 1.0f);
    ui_logo(TV_S(l, l->canais[c].logo), TV_S(l, l->canais[c].nome), (GfxRect){ r.x + 84, r.y + 14, 104, r.h - 28 }, 1.0f);
    {
      float nx = r.x + 206, nw = r.w - 220;
      if (tvcfg_favorito(TV_S(l, l->canais[c].chave))) {
        float sw = ui_texto(TXT_BODY, "★", nx, r.y + 14, f ? 0xC08A00 : 0xF5C542, 1.0f);
        nx += sw + 10; nw -= sw + 10;
      }
      ui_texto_corta(TXT_BODY, TV_S(l, l->canais[c].nome), nx, r.y + 14, nw, f ? 0x0B1020 : UI_BRANCO, 1.0f);
    }
    if (p) {
      ui_texto_corta(TXT_CAPTION2, tvguia_str(p->titulo), r.x + 206, r.y + 50, r.w - 220, f ? 0x3A4660 : UI_CINZA, 1.0f);
      if (p->fim > p->ini) {
        GfxRect pb = { r.x + 206, r.y + r.h - 10, r.w - 236, 4 };
        float fr = (float)(agoraS - p->ini) / (float)(p->fim - p->ini);
        ui_cor(pb, 0.5f, f ? 0x0B1020 : 0xFFFFFF, f ? 0.15f : 0.12f);
        ui_cor((GfxRect){ pb.x, pb.y, pb.w * fminf(1.0f, fmaxf(0.0f, fr)), pb.h }, 0.5f, f ? UI_AZUL : UI_AZUL_CLARO, 1.0f);
      }
    } else ui_texto_corta(TXT_CAPTION2, tvlista_canal_grupo(c), r.x + 206, r.y + 50, r.w - 220, f ? 0x3A4660 : UI_APAGADO, 1.0f);
    if (c == canal) ui_cor((GfxRect){ r.x - 14, r.y + 20, 6, r.h - 40 }, 0.5f, UI_AZUL_CLARO, 1.0f);
  }
  {
    const int t[] = { UI_K_OK, UI_K_LR, UI_K_C };
    const char *r[] = { T("Ver"), T("Grupo"), T("Favorito") };
    ui_teclas(LST_W - 40, 1010, t, r, 3, 0.9f);
  }
}

static void desenharBarra(void) {
  const TvLista *l = L();
  int pr, nOp, navegando, vivo = 0;
  const TvProg *p, *q = NULL;
  float a, x = 328, w;
  char b[600], h1[32], h2[32], dia[32];
  if (!l || canal < 0 || !barraAte) return;
  a = barraOffset || barraInfo ? 1.0f : fminf(1.0f, (float)(barraAte - agoraTk) / 400.0f);
  pr = barraProg();
  p = tvguia_prog(pr);
  nOp = nOpcoes(canal);
  navegando = barraOffset != 0;
  gfx_veu_css((GfxRect){ 0, 520, 1920, 560 }, 0, 1.2f, 1.0f, 0.92f * a);
  ui_cor((GfxRect){ 60, 752, 1800, 284 }, 0.06f, 0x1E222C, 0.9f * a);
  ui_cor((GfxRect){ 100, 786, 200, 112 }, 0.1f, 0x2C3140, a);
  ui_logo(TV_S(l, l->canais[canal].logo), TV_S(l, l->canais[canal].nome), (GfxRect){ 114, 796, 172, 92 }, a);
  snprintf(b, sizeof b, "%s", TV_S(l, l->canais[canal].nome));
  {
    char nb[16];
    snprintf(nb, sizeof nb, "%d", numeroDe(canal));
    ui_texto(TXT_HEADLINE, nb, 104, 918, UI_BRANCO, a);
  }
  if (nOp > 1) {
    char o[64];
    snprintf(o, sizeof o, T("Opción %d de %d"), opcao + 1, nOp);
    snprintf(b + strlen(b), sizeof b - strlen(b), "   ·   %s", o);
  }
  ui_texto_corta(TXT_ROW_TITULO, b, x, 780, 1050, 0xC9C9D6, a);
  ui_hora(agoraS, h1, sizeof h1);
  ui_texto_dir(TXT_ROW_TITULO, h1, 1820, 780, 0xC9C9D6, a);
  if (p) vivo = p->ini <= agoraS && p->fim > agoraS;
  {
    const char *badge = navegando ? (p && p->ini > agoraS ? T("MÁS TARDE") : T("ANTES")) : T("EN VIVO");
    float bw = fmaxf(124.0f, ui_largura(TXT_G23B, badge) + 32.0f), tx = x + bw + 14;
    ui_cor((GfxRect){ x, 824, bw, 36 }, 0.2f, navegando ? 0x4A5060 : UI_VERMELHO, a);
    ui_texto_centro(TXT_G23B, badge, x + bw * 0.5f, 824 + (36 - ui_altura(TXT_G23B)) * 0.5f, UI_BRANCO, a);
    b[0] = 0;
    if (video_pronto() && video_altura() > 0) snprintf(b, sizeof b, "%dp", video_altura());
    if (opcaoStreamtp()) snprintf(b + strlen(b), sizeof b - strlen(b), "%s%s", b[0] ? "   ·   " : "", tvstreamtp_etiqueta(TV_S(l, l->ops[l->canais[canal].op0 + opcao].url)));
    if (tvcfg_favorito(TV_S(l, l->canais[canal].chave))) snprintf(b + strlen(b), sizeof b - strlen(b), "%s★ %s", b[0] ? "   ·   " : "", T("Favorito"));
    if (b[0]) ui_texto(TXT_G23B, b, tx, 824 + (36 - ui_altura(TXT_G23B)) * 0.5f, 0xA9A9B8, a);
  }
  if (p) {
    w = ui_texto_corta(TXT_TITULO3, tvguia_str(p->titulo), x, 866, 1250, UI_BRANCO, a);
    if (avisoMarcado(canal, pr)) gfx_icone((GfxRect){ x + w + 18, 878, 34, 34 }, "aj_bell", 0.48f, 0.77f, 1.0f, a);
    ui_hora(p->ini, h1, sizeof h1);
    ui_hora(p->fim, h2, sizeof h2);
    ui_texto_dir(TXT_CALLOUT, h1, 300, 970, 0xC9C9D6, a);
    ui_texto(TXT_CALLOUT, h2, 1696, 970, 0xC9C9D6, a);
    ui_cor((GfxRect){ x, 984, 1350, 6 }, 0.5f, 0x5A5A66, 0.8f * a);
    if (!navegando && vivo) ui_cor((GfxRect){ x, 984, 1350.0f * (float)(agoraS - p->ini) / (float)(p->fim - p->ini), 6 }, 0.5f, 0xFFFFFF, a);
    else if (p->fim <= agoraS) ui_cor((GfxRect){ x, 984, 1350, 6 }, 0.5f, 0xFFFFFF, a);
    q = tvguia_prog(pr + 1);
    if (q && q->canal != p->canal) q = NULL;
  } else ui_texto_corta(TXT_TITULO3, TV_S(l, l->canais[canal].nome), x, 866, 1250, UI_BRANCO, a);
  if (navegando && p) {
    char hf[64];
    ui_dia(p->ini, dia, sizeof dia);
    ui_hora_faixa(p->ini, p->fim, hf, sizeof hf);
    snprintf(b, sizeof b, "%s  ·  %s", dia, hf);
    if (avisoMarcado(canal, pr)) snprintf(b + strlen(b), sizeof b - strlen(b), "  ·  %s", T("Con aviso"));
    ui_texto_corta(TXT_PLR_CORPO, b, x, 928, 1350, 0xA9A9B8, a);
  } else if (q) {
    ui_hora(q->ini, h1, sizeof h1);
    snprintf(b, sizeof b, "%s:  %s  ·  %s", T("A continuación"), tvguia_str(q->titulo), h1);
    ui_texto_corta(TXT_PLR_CORPO, b, x, 928, 1350, 0xA9A9B8, a);
  } else if (!p) ui_texto_corta(TXT_PLR_CORPO, T("Sin información de programación"), x, 928, 1350, 0xA9A9B8, a);
  else ui_texto_corta(TXT_PLR_CORPO, tvlista_canal_grupo(canal), x, 928, 1350, 0xA9A9B8, a);
  if (p && (barraInfo || navegando)) {
    const char *d = tvguia_str(p->desc), *sub = tvguia_str(p->sub);
    float y = 600;
    if (!d[0] && !sub[0]) return;
    ui_cor((GfxRect){ 60, 580, 1800, 160 }, 0.08f, 0x1E222C, 0.85f * a);
    if (sub[0]) { ui_texto_corta(TXT_CW_TITULO, sub, 100, y, 1720, UI_BRANCO, a); y += 40; }
    ui_bloco(TXT_DET_SIN, d, 100, y, 1720, 36, sub[0] ? 2 : 3, 0xDCE0EA, a);
  }
}

static void playerDesenhar(void) {
  const TvLista *l = L();
  ui_cor((GfxRect){ 0, 0, 1920, 1080 }, 0.0f, 0x000000, 1.0f);
  if (!semSinal && modoVideo == MV_CHEIO) gfx_furo((GfxRect){ 0, 0, 1920, 1080 });
  if (l && canal >= 0 && !semSinal && !prontoEm) ui_spinner(960, 540, 36, 1.0f);
  if (l && canal >= 0 && semSinal) {
    ui_texto_centro(TXT_HEADLINE, T("Este canal no está disponible"), 960, 470, UI_BRANCO, 1.0f);
    ui_texto_centro(TXT_PLR_CORPO, T("Probamos todas sus opciones sin éxito."), 960, 530, UI_CINZA, 1.0f);
  }
  desenharBarra();
  if (listaAberta) desenharLista();
}
