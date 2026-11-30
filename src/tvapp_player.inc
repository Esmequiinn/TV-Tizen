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
  if (k == K_RW || k == K_C) { mudarOpcao(-1); return; }
  if (k == K_FF || k == K_B) { mudarOpcao(1); return; }
  if (k == K_INFO) {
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
  for (i = listaTopo; i < nFiltro && i < listaTopo + LST_N; i++) {
    int c = filtro[i], f = i == listaSel, pr = progAtual(c, agoraS);
    const TvProg *p = tvguia_prog(pr);
    GfxRect r = { 40, LST_TOPO + (float)(i - listaTopo) * LST_LINHA, LST_W - 80, LST_LINHA - 8 };
    char num[16];
    if (f) ui_cor(r, 0.14f, 0xFFFFFF, 1.0f);
    snprintf(num, sizeof num, "%d", c + 1);
    ui_texto(TXT_G22M, num, r.x + 18, r.y + (r.h - ui_altura(TXT_G22M)) * 0.5f, f ? 0x3A4660 : UI_APAGADO, 1.0f);
    ui_logo(TV_S(l, l->canais[c].logo), TV_S(l, l->canais[c].nome), (GfxRect){ r.x + 84, r.y + 14, 104, r.h - 28 }, 1.0f);
    ui_texto_corta(TXT_BODY, TV_S(l, l->canais[c].nome), r.x + 206, r.y + 14, r.w - 220, f ? 0x0B1020 : UI_BRANCO, 1.0f);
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
    const int t[] = { UI_K_OK, UI_K_LR, UI_K_BACK };
    const char *r[] = { T("Ver"), T("Grupo"), T("Cerrar") };
    ui_teclas(LST_W - 40, 1010, t, r, 3, 0.9f);
  }
}

static void desenharBarra(void) {
  const TvLista *l = L();
  int pr, nOp;
  const TvProg *p;
  float a, y0 = 700, x = 300;
  char b[300], hf[64], dia[32];
  if (!l || canal < 0 || !barraAte) return;
  a = barraOffset || barraInfo ? 1.0f : fminf(1.0f, (float)(barraAte - agoraTk) / 400.0f);
  pr = barraProg();
  p = tvguia_prog(pr);
  nOp = nOpcoes(canal);
  gfx_veu_css((GfxRect){ 0, 520, 1920, 560 }, 0, 1.3f, 1.0f, 0.95f * a);
  gfx_veu_css((GfxRect){ 0, 0, 1920, 160 }, 1, 1.4f, 1.0f, 0.6f * a);
  ui_hora(agoraS, hf, sizeof hf);
  ui_texto_dir(TXT_HEADLINE, hf, 1840, 48, UI_BRANCO, a);
  ui_cor((GfxRect){ 80, y0, 180, 108 }, 0.1f, 0xFFFFFF, 0.08f * a);
  ui_logo(TV_S(l, l->canais[canal].logo), TV_S(l, l->canais[canal].nome), (GfxRect){ 92, y0 + 10, 156, 88 }, a);
  snprintf(b, sizeof b, "%d", canal + 1);
  ui_texto_centro(TXT_HEADLINE, b, 170, y0 + 124, UI_BRANCO, a);
  snprintf(b, sizeof b, "%s", TV_S(l, l->canais[canal].nome));
  {
    float w = ui_texto_corta(TXT_CW_TITULO, b, x, y0, 900, 0xDCE6F5, a);
    if (nOp > 1) {
      char o[64];
      float ow;
      snprintf(o, sizeof o, T("Opción %d/%d"), opcao + 1, nOp);
      ow = ui_largura(TXT_G20B, o) + 28;
      ui_cor((GfxRect){ x + w + 20, y0 - 2, ow, 36 }, 0.5f, 0xFFFFFF, 0.14f * a);
      ui_texto(TXT_G20B, o, x + w + 34, y0 - 2 + (36 - ui_altura(TXT_G20B)) * 0.5f, UI_BRANCO, a);
    }
  }
  if (p) {
    int vivo = p->ini <= agoraS && p->fim > agoraS;
    float wt;
    const char *rot = barraOffset < 0 ? T("Antes") : barraOffset > 0 ? (p->ini > agoraS ? T("Más tarde") : T("Ahora")) : (vivo ? T("Ahora") : T("A continuación"));
    ui_texto(TXT_G20B, rot, x, y0 + 46, barraOffset ? 0xF5C542 : UI_AZUL_CLARO, a);
    wt = ui_texto_corta(TXT_PLR_TITULO, tvguia_str(p->titulo), x, y0 + 72, 1300, UI_BRANCO, a);
    if (avisoMarcado(canal, pr)) gfx_icone((GfxRect){ x + wt + 20, y0 + 90, 36, 36 }, "aj_bell", 0.48f, 0.77f, 1.0f, a);
    ui_hora_faixa(p->ini, p->fim, hf, sizeof hf);
    ui_dia(p->ini, dia, sizeof dia);
    snprintf(b, sizeof b, "%s · %s", dia, hf);
    ui_texto(TXT_DET_META, b, x, y0 + 148, UI_CINZA, a);
    if (vivo) ui_progresso((GfxRect){ x + 360, y0 + 160, 520, 6 }, (float)(agoraS - p->ini) / (float)(p->fim - p->ini), a);
    if (tvguia_str(p->sub)[0]) ui_texto_corta(TXT_G22M, tvguia_str(p->sub), x, y0 + 190, 1300, 0xDCE6F5, a);
    if (barraInfo || barraOffset) ui_bloco(TXT_CAPTION, tvguia_str(p->desc), x, y0 + (tvguia_str(p->sub)[0] ? 226 : 192), 1300, 31, barraInfo ? 4 : 2, UI_CINZA, a);
    if (!barraOffset) {
      const TvProg *q = tvguia_prog(pr + 1);
      if (q && q->canal == p->canal) {
        char h2[32];
        ui_hora(q->ini, h2, sizeof h2);
        snprintf(b, sizeof b, "%s  %s  ·  %s", T("Después"), h2, tvguia_str(q->titulo));
        ui_texto_corta(TXT_CAPTION, b, 1640 - 700, y0 + 148, 700, UI_APAGADO, a);
      }
    }
  } else {
    ui_texto(TXT_PLR_TITULO, TV_S(l, l->canais[canal].nome), x, y0 + 60, UI_BRANCO, a);
    ui_texto(TXT_DET_META, T("Sin información de programación"), x, y0 + 136, UI_CINZA, a);
  }
  {
    int t[6];
    const char *r[6];
    int n = 0;
    t[n] = UI_K_OK2; r[n++] = T("Canales");
    t[n] = UI_K_LR; r[n++] = T("Programas");
    if (p && p->ini > agoraS) { t[n] = UI_K_A; r[n++] = T("Aviso"); }
    if (nOp > 1) { t[n] = UI_K_RWFF; r[n++] = T("Opción"); }
    t[n] = UI_K_INFO; r[n++] = T("Detalles");
    t[n] = UI_K_GUIDE; r[n++] = T("Guía");
    ui_teclas(1840, 1010, t, r, n, 0.9f * a);
  }
}

static void playerDesenhar(void) {
  const TvLista *l = L();
  ui_cor((GfxRect){ 0, 0, 1920, 1080 }, 0.0f, 0x000000, 1.0f);
  if (!semSinal && modoVideo == MV_CHEIO) gfx_furo((GfxRect){ 0, 0, 1920, 1080 });
  if (l && canal >= 0 && !semSinal && !prontoEm) {
    ui_logo(TV_S(l, l->canais[canal].logo), TV_S(l, l->canais[canal].nome), (GfxRect){ 760, 380, 400, 220 }, 0.5f);
    ui_spinner(960, 680, 32, 1.0f);
    if (agoraTk - tocouEm > 5000) {
      char b[96];
      snprintf(b, sizeof b, T("Conectando… opción %d de %d"), opcao + 1, nOpcoes(canal));
      ui_texto_centro(TXT_CAPTION, b, 960, 740, UI_CINZA, 1.0f);
    }
    if (!barraAte && !listaAberta) {
      char b[260];
      snprintf(b, sizeof b, "%d  ·  %s", canal + 1, TV_S(l, l->canais[canal].nome));
      ui_texto_centro(TXT_CW_TITULO, b, 960, 320, UI_BRANCO, 1.0f);
    }
  }
  if (l && canal >= 0 && semSinal) {
    const int t[] = { UI_K_OK, UI_K_RWFF, UI_K_CH };
    const char *r[] = { T("Reintentar"), T("Opción"), T("Cambiar canal") };
    ui_logo(TV_S(l, l->canais[canal].logo), TV_S(l, l->canais[canal].nome), (GfxRect){ 760, 300, 400, 200 }, 0.6f);
    ui_texto_centro(TXT_HEADLINE, T("Este canal no está disponible"), 960, 540, UI_BRANCO, 1.0f);
    ui_texto_centro(TXT_CAPTION, T("Probamos todas sus opciones sin éxito."), 960, 600, UI_CINZA, 1.0f);
    ui_teclas(960 + ui_teclas_largura(t, r, 3) * 0.5f, 680, t, r, 3, 1.0f);
  }
  desenharBarra();
  if (listaAberta) desenharLista();
}
