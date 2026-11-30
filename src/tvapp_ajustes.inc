enum { AJ_LISTA, AJ_EPG, AJ_TMDB, AJ_IDIOMA, AJ_HORA, AJ_RECARREGAR, AJ_RECENTES, AJ_ATUALIZAR, AJ_N };

static char *campoTexto(int c, size_t *n) {
  if (c == 0) { *n = sizeof tvcfg.lista; return tvcfg.lista; }
  if (c == 1) { *n = sizeof tvcfg.epg; return tvcfg.epg; }
  *n = sizeof tvcfg.tmdb;
  return tvcfg.tmdb;
}

static const char *campoTitulo(int c) {
  return c == 0 ? T("Lista de canales (M3U)") : c == 1 ? T("Guía de programación (EPG)") : T("Clave de TMDB");
}

static const char *campoAjuda(int c) {
  if (c == 0) return T("Pega la dirección completa de tu lista. Puede terminar en .m3u, .m3u8 o no tener extensión.");
  if (c == 1) return T("Opcional. Si la dejas vacía se usa la guía que indica tu lista. Puedes poner varias separadas por comas.");
  return T("Opcional. Con una clave de themoviedb.org se muestran pósters de lo que viste.");
}

static void abrirModal(int campo) {
  size_t n;
  const char *v = campoTexto(campo, &n);
  modal = campo;
  snprintf(modalTxt, sizeof modalTxt, "%s", v);
  modalFoco = modalTxt[0] ? 1 : 0;
  modalCursor = agoraTk;
  modalQrOk = 0;
  if (celular_disponivel() && celular_abrir(campoTitulo(campo))) modalQrOk = qr_gerar(&modalQr, celular_url());
}

static void fecharModal(void) {
  if (texto_sistema_aberto()) texto_sistema_fechar();
  celular_fechar();
  modal = -1;
}

static void aparar(char *s) {
  size_t i = 0, n;
  while (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r') i++;
  if (i) memmove(s, s + i, strlen(s + i) + 1);
  n = strlen(s);
  while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = 0;
}

static void salvarModal(void) {
  size_t n;
  char *dst = campoTexto(modal, &n);
  int campo = modal, mudou;
  aparar(modalTxt);
  mudou = strcmp(dst, modalTxt) != 0;
  snprintf(dst, n, "%s", modalTxt);
  tvcfg_salvar();
  fecharModal();
  if (campo == 0) {
    if (!tvcfg.lista[0]) return;
    if (mudou || !L()) tvlista_recarregar(1);
    if (tela == TELA_BOAS) { tela = TELA_INICIO; zona = ZONA_FILEIRAS; }
    toast(T("Lista guardada"));
  } else if (campo == 1) {
    if (mudou && L()) tvguia_atualizar(L(), 1);
    toast(T("Guía guardada"));
  } else toast(T("Clave guardada"));
}

static void apagarUltimo(char *s) {
  size_t n = strlen(s);
  if (!n) return;
  n--;
  while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
  s[n] = 0;
}

static void acrescentar(const char *t) {
  size_t n = strlen(modalTxt);
  snprintf(modalTxt + n, sizeof modalTxt - n, "%s", t);
  modalCursor = agoraTk;
  modalFoco = 1;
}

static void modalAtualizar(void) {
  char buf[CEL_CORPO_MAX + 1];
  if (celular_pegar(buf, sizeof buf)) {
    snprintf(modalTxt, sizeof modalTxt, "%s", buf);
    aparar(modalTxt);
    modalFoco = 1;
    toast(T("Recibido desde tu teléfono"));
  }
}

static void modalEvento(const SDL_Event *e) {
  SDL_Keycode k;
  if (e->type == texto_sistema_evento()) {
    if (e->user.code == TS_EV_TEXTO) snprintf(modalTxt, sizeof modalTxt, "%s", texto_sistema_valor());
    else if (e->user.code == TS_EV_FIM) modalFoco = 1;
    return;
  }
  if (texto_sistema_aberto() && texto_sistema_engole(e)) return;
  if (e->type == SDL_TEXTINPUT) { acrescentar(e->text.text); return; }
  if (e->type != SDL_KEYDOWN) return;
  k = e->key.keysym.sym;
#ifdef NV_TPK
  if (k >= SDLK_0 && k <= SDLK_9) { char d[2] = { (char)k, 0 }; acrescentar(d); return; }
  if (k == SDLK_MINUS) { acrescentar("-"); return; }
#endif
  if (k == SDLK_BACKSPACE) { apagarUltimo(modalTxt); modalCursor = agoraTk; return; }
  if (k == SDLK_LEFT && modalFoco > 0) modalFoco--;
  else if (k == SDLK_RIGHT && modalFoco < 3) modalFoco++;
  else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
    if (modalFoco == 0) {
      if (texto_sistema_disponivel() & TS_TECLADO) texto_sistema_abrir(modalTxt, 0);
      else toast(T("Usa un teclado o tu teléfono para escribir"));
    } else if (modalFoco == 1) salvarModal();
    else if (modalFoco == 2) { modalTxt[0] = 0; modalFoco = 0; }
    else fecharModal();
  } else if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) fecharModal();
}

static void modalDesenhar(void) {
  GfxRect r = { 230, 160, 1460, 760 };
  GfxRect campo = { r.x + 56, r.y + 196, 860, 92 };
  const char *bt[4];
  float bx = r.x + 56;
  int i;
  ui_cor((GfxRect){ 0, 0, 1920, 1080 }, 0.0f, 0x000000, 0.72f);
  ui_cor(r, 0.05f, 0x111A2E, 1.0f);
  ui_texto(TXT_TITULO3, campoTitulo(modal), r.x + 56, r.y + 52, UI_BRANCO, 1.0f);
  ui_bloco(TXT_CAPTION, campoAjuda(modal), r.x + 56, r.y + 118, 860, 30, 2, UI_CINZA, 1.0f);
  ui_cor(campo, 0.14f, 0x070C18, 1.0f);
  gfx_anel(campo, 0.14f, 2.0f, 1.0f, 1.0f, 1.0f, texto_sistema_aberto() ? 0.9f : 0.25f);
  {
    const char *s = modalTxt;
    float maxW = campo.w - 60;
    char vis[TVCFG_URL];
    const char *mostrar = s;
    if (modal == 2 && strlen(s) > 8) {
      size_t n = strlen(s), i2;
      for (i2 = 0; i2 < n - 4 && i2 < sizeof vis - 8; i2++) vis[i2] = '*';
      snprintf(vis + i2, sizeof vis - i2, "%s", s + n - 4);
      mostrar = vis;
    }
    while (*mostrar && ui_largura(TXT_PLR_CORPO, mostrar) > maxW) {
      mostrar++;
      while (((unsigned char)*mostrar & 0xC0) == 0x80) mostrar++;
    }
    if (*s) {
      float w = ui_texto(TXT_PLR_CORPO, mostrar, campo.x + 28, campo.y + (campo.h - ui_altura(TXT_PLR_CORPO)) * 0.5f, UI_BRANCO, 1.0f);
      if (((agoraTk - modalCursor) / 530) % 2 == 0) ui_cor((GfxRect){ campo.x + 30 + w, campo.y + 24, 3, campo.h - 48 }, 0.0f, UI_AZUL_CLARO, 1.0f);
    } else {
      ui_texto(TXT_PLR_CORPO, modal == 0 ? "http://…" : "", campo.x + 28, campo.y + (campo.h - ui_altura(TXT_PLR_CORPO)) * 0.5f, UI_APAGADO, 1.0f);
      if (((agoraTk - modalCursor) / 530) % 2 == 0) ui_cor((GfxRect){ campo.x + 28, campo.y + 24, 3, campo.h - 48 }, 0.0f, UI_AZUL_CLARO, 1.0f);
    }
  }
  ui_texto(TXT_CAPTION, T("También puedes escribir con un teclado conectado a la TV."), r.x + 56, campo.y + campo.h + 24, UI_APAGADO, 1.0f);
  {
    GfxRect q = { r.x + 1010, r.y + 120, 360, 360 };
    ui_cor(q, 0.04f, 0xFFFFFF, 1.0f);
    if (modalQrOk && modalQr.lado > 0) {
      float m = (q.w - 40) / (float)modalQr.lado;
      int x, y;
      for (y = 0; y < modalQr.lado; y++)
        for (x = 0; x < modalQr.lado; x++)
          if (qr_modulo(&modalQr, x, y)) gfx_cor((GfxRect){ q.x + 20 + (float)x * m, q.y + 20 + (float)y * m, m + 0.6f, m + 0.6f }, 0.0f, 0.04f, 0.06f, 0.12f, 1.0f);
      ui_texto_centro(TXT_G22M, T("Escríbelo desde tu teléfono"), q.x + q.w * 0.5f, q.y + q.h + 24, UI_BRANCO, 1.0f);
      ui_bloco(TXT_CAPTION2, T("Escanea el código con la cámara. Tu teléfono debe estar en la misma red Wi-Fi que la TV."), q.x, q.y + q.h + 62, q.w, 28, 3, UI_CINZA, 1.0f);
    } else {
      ui_bloco(TXT_CAPTION, T("Conecta la TV a tu red para escribir desde el teléfono."), q.x + 30, q.y + 140, q.w - 60, 30, 3, 0x3A4660, 1.0f);
    }
  }
  bt[0] = T("Escribir con el control");
  bt[1] = T("Guardar");
  bt[2] = T("Borrar");
  bt[3] = T("Cancelar");
  for (i = 0; i < 4; i++) {
    float w = ui_largura(TXT_BODY, bt[i]) + 64;
    GfxRect b = { bx, r.y + r.h - 124, w, 76 };
    int f = modalFoco == i;
    ui_cor(b, 0.5f, f ? 0xFFFFFF : 0x22304F, 1.0f);
    ui_texto_centro(TXT_BODY, bt[i], b.x + b.w * 0.5f, b.y + (b.h - ui_altura(TXT_BODY)) * 0.5f, f ? 0x0B1020 : UI_BRANCO, 1.0f);
    bx += w + 20;
  }
}

static const char *ajRotulo(int i) {
  switch (i) {
    case AJ_LISTA: return T("Lista de canales (M3U)");
    case AJ_EPG: return T("Guía de programación (EPG)");
    case AJ_TMDB: return T("Clave de TMDB");
    case AJ_IDIOMA: return T("Idioma");
    case AJ_HORA: return T("Formato de hora");
    case AJ_RECARREGAR: return T("Actualizar lista y guía ahora");
    case AJ_RECENTES: return T("Borrar vistos recientemente");
    default: return T("Buscar actualización de la app");
  }
}

static const char *ajIcone(int i) {
  static const char *const I[AJ_N] = { "aj_list-video", "aj_calendar", "aj_key-round", "aj_languages", "aj_clock", "aj_rotate-cw", "aj_delete", "aj_download" };
  return I[i];
}

static void ajValor(int i, char *dst, size_t n) {
  switch (i) {
    case AJ_LISTA: snprintf(dst, n, "%s", tvcfg.lista[0] ? tvcfg.lista : T("Sin configurar")); break;
    case AJ_EPG: snprintf(dst, n, "%s", tvcfg.epg[0] ? tvcfg.epg : T("Automática (la de tu lista)")); break;
    case AJ_TMDB: {
      size_t k = strlen(tvcfg.tmdb);
      if (!k) snprintf(dst, n, "%s", T("Sin configurar"));
      else snprintf(dst, n, "••••%s", k > 4 ? tvcfg.tmdb + k - 4 : tvcfg.tmdb);
      break;
    }
    case AJ_IDIOMA: snprintf(dst, n, "%s", idiomaNome(tvcfg.idioma)); break;
    case AJ_HORA: snprintf(dst, n, "%s", tvcfg.h12 ? T("12 horas (8:30 p. m.)") : T("24 horas (20:30)")); break;
    case AJ_RECARREGAR: {
      int sl = tvlista_estado(), sg = tvguia_estado();
      if (sl == TVL_REDE || sl == TVL_LOCAL) snprintf(dst, n, "%s", T("Actualizando lista…"));
      else if (sg == TVG_REDE) snprintf(dst, n, T("Actualizando guía… %.1f MB"), (double)tvguia_bytes() / 1048576.0);
      else snprintf(dst, n, "%s", T("Descarga de nuevo tus canales y la programación"));
      break;
    }
    case AJ_RECENTES: snprintf(dst, n, "%s", T("Limpia la fila de inicio")); break;
    default: {
      int b = atualizacao_busca();
      if (b == ATUALIZACAO_BUSCA_PROCURANDO) snprintf(dst, n, "%s", T("Buscando…"));
      else if (b == ATUALIZACAO_BUSCA_NOVA || atualizacao_nova()[0]) snprintf(dst, n, T("Nueva versión %s disponible"), atualizacao_nova());
      else if (b == ATUALIZACAO_BUSCA_EM_DIA) snprintf(dst, n, T("Tienes la versión más reciente (%s)"), NV_VERSAO);
      else if (b == ATUALIZACAO_BUSCA_ERRO) snprintf(dst, n, "%s", T("No se pudo comprobar ahora"));
      else snprintf(dst, n, T("Versión %s"), NV_VERSAO);
    }
  }
}

static void ajustesEvento(SDL_Keycode k) {
  if (k == SDLK_UP) { if (ajSel > 0) ajSel--; }
  else if (k == SDLK_DOWN) { if (ajSel < AJ_N - 1) ajSel++; }
  else if (k == SDLK_RETURN) {
    switch (ajSel) {
      case AJ_LISTA: abrirModal(0); break;
      case AJ_EPG: abrirModal(1); break;
      case AJ_TMDB: abrirModal(2); break;
      case AJ_IDIOMA: idiomaCiclar(); break;
      case AJ_HORA: tvcfg.h12 = !tvcfg.h12; tvcfg_salvar(); break;
      case AJ_RECARREGAR:
        tvlista_recarregar(1);
        guiaForcar = 1;
        toast(T("Actualizando lista y guía"));
        ajStatusAte = agoraTk + 4000;
        break;
      case AJ_RECENTES: tvcfg_recentes_limpar(); nRecentes = -1; toast(T("Listo")); break;
      default:
        if (atualizacao_nova()[0]) atualizacao_abrir();
        else atualizacao_procurar_agora();
    }
  } else if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) {
    if (!tvcfg.lista[0]) tela = TELA_BOAS;
    else irInicio(0);
  }
}

static void ajustesDesenhar(void) {
  const TvLista *l = L();
  const TvGuia *G = tvguia();
  int i;
  char v[TVCFG_URL + 64];
  float y;
  ui_fundo();
  ui_marca(80, 40, 64, 1.0f);
  ui_texto(TXT_TITULO3, T("Ajustes"), 168, 44, UI_BRANCO, 1.0f);
  for (i = 0; i < AJ_N; i++) {
    GfxRect r = { 80, 160 + (float)i * 104, 900, 92 };
    int f = i == ajSel;
    ui_cor(r, 0.16f, f ? 0xFFFFFF : 0x111A2E, 1.0f);
    gfx_icone((GfxRect){ r.x + 28, r.y + 30, 32, 32 }, ajIcone(i), f ? 0.05f : 0.75f, f ? 0.07f : 0.82f, f ? 0.12f : 0.92f, 1.0f);
    ui_texto_corta(TXT_CW_TITULO, ajRotulo(i), r.x + 84, r.y + 12, r.w - 110, f ? 0x0B1020 : UI_BRANCO, 1.0f);
    ajValor(i, v, sizeof v);
    ui_texto_corta(TXT_CAPTION, v, r.x + 84, r.y + 52, r.w - 110, f ? 0x3A4660 : UI_CINZA, 1.0f);
  }
  {
    GfxRect p = { 1040, 160, 800, 400 };
    char b[300];
    ui_cor(p, 0.06f, 0x111A2E, 1.0f);
    y = p.y + 36;
    ui_texto(TXT_G22M, T("Estado"), p.x + 40, y, UI_APAGADO, 1.0f);
    y += 50;
    if (l) snprintf(b, sizeof b, T("%d canales en %d grupos"), l->nCanais, l->nGrupos);
    else if (tvlista_estado() == TVL_ERRO) snprintf(b, sizeof b, "%s: %s", T("Lista"), T(tvlista_erro()));
    else snprintf(b, sizeof b, "%s", tvcfg.lista[0] ? T("Cargando canales…") : T("Aún no agregas una lista"));
    gfx_icone((GfxRect){ p.x + 40, y + 2, 30, 30 }, "aj_tv-minimal-play", 0.48f, 0.77f, 1.0f, 1.0f);
    ui_texto_corta(TXT_CW_TITULO, b, p.x + 88, y, p.w - 120, UI_BRANCO, 1.0f);
    y += 64;
    if (G && l) {
      int n = 0, k;
      for (k = 0; k < l->nCanais; k++) if (l->canais[k].epg >= 0) n++;
      snprintf(b, sizeof b, T("%d canales con guía"), n);
    } else if (tvguia_estado() == TVG_ERRO) snprintf(b, sizeof b, "%s: %s", T("Guía"), T(tvguia_erro()));
    else if (tvguia_estado() == TVG_REDE) snprintf(b, sizeof b, T("Actualizando guía… %.1f MB"), (double)tvguia_bytes() / 1048576.0);
    else snprintf(b, sizeof b, "%s", T("Sin guía todavía"));
    gfx_icone((GfxRect){ p.x + 40, y + 2, 30, 30 }, "aj_calendar", 0.48f, 0.77f, 1.0f, 1.0f);
    ui_texto_corta(TXT_CW_TITULO, b, p.x + 88, y, p.w - 120, UI_BRANCO, 1.0f);
    y += 64;
    if (G) {
      long long d = agoraS - G->quando;
      if (d < 3600) snprintf(b, sizeof b, T("Guía actualizada hace %d min"), (int)(d / 60));
      else snprintf(b, sizeof b, T("Guía actualizada hace %d h"), (int)(d / 3600));
      ui_texto(TXT_CAPTION, b, p.x + 88, y, UI_CINZA, 1.0f);
      y += 44;
    }
    snprintf(b, sizeof b, "TV %s", NV_VERSAO);
    ui_texto(TXT_CAPTION, b, p.x + 40, p.y + p.h - 56, UI_APAGADO, 1.0f);
  }
  {
    const int t[] = { UI_K_UD, UI_K_OK, UI_K_BACK };
    const char *r[] = { T("Elegir"), T("Cambiar"), T("Volver") };
    ui_teclas(1840, 1010, t, r, 3, 0.9f);
  }
}
