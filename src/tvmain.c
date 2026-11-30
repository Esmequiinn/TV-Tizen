#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "gl_compat.h"
#include "gfx.h"
#include "text.h"
#include "tex_cache.h"
#include "video.h"
#include "dados.h"
#include "rede.h"
#include "marco.h"
#include "entrada_texto.h"
#include "atualizacao.h"
#include "layout.h"
#include "tvapp.h"
#ifdef NV_TPK
#include "tpk.h"
#endif

int main(int argc, char **argv) {
  char dirBuf[512], dirRec[512], ca[700], cache[700];
  const char *dirArte = NULL;
  SDL_Window *win;
  SDL_GLContext ctx;
  int dw = 1920, dh = 1080, rodando = 1;
  Uint32 antes;
  char *barra;
  setlocale(LC_ALL, "");
  setlocale(LC_NUMERIC, "C");
  if (!getenv("XDG_RUNTIME_DIR")) setenv("XDG_RUNTIME_DIR", "/tmp/xdg", 1);
  {
    const char *log = getenv("NUVIO_LOG");
    if (log && *log) {
      const char *ant = getenv("NUVIO_LOG_ANTERIOR");
      if (ant && *ant) rename(log, ant);
      if (freopen(log, "w", stdout)) { fflush(stderr); dup2(fileno(stdout), fileno(stderr)); }
    }
  }
  setvbuf(stdout, NULL, _IOLBF, 0);
  printf("[tv] arranque %s\n", NV_VERSAO);
  if (argc > 1 && argv[1][0] != '{') dirArte = argv[1];
  if (!dirArte) {
    char *base = SDL_GetBasePath();
    if (base) { snprintf(dirBuf, sizeof dirBuf, "%sart", base); SDL_free(base); dirArte = dirBuf; }
    else dirArte = "/tmp/art";
  }
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) { printf("[tv] SDL_Init: %s\n", SDL_GetError()); return 1; }
  IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
  SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
  dados_iniciar(dirArte);
#ifdef NV_TPK
  tpk_pedir_saida(1920, 1080);
  win = SDL_CreateWindow("TV", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1920, 1080, SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN);
#else
  {
    int w = 1280, h = 720;
    const char *g = getenv("TV_JANELA");
    if (g && sscanf(g, "%dx%d", &w, &h) != 2) { w = 1280; h = 720; }
    win = SDL_CreateWindow("TV", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI);
  }
#endif
  if (!win) { printf("[tv] janela: %s\n", SDL_GetError()); SDL_Quit(); return 2; }
  ctx = SDL_GL_CreateContext(win);
  if (!ctx) { printf("[tv] sem contexto GL: %s\n", SDL_GetError()); SDL_Quit(); return 2; }
  SDL_GL_SetSwapInterval(1);
  SDL_GL_GetDrawableSize(win, &dw, &dh);
  printf("[tv] drawable=%dx%d\n", dw, dh);
  video_escala_definir(dw, dh);
  glViewport(0, 0, dw, dh);
  gfx_tamanho_alvo(dw, dh);
  marco_iniciar();
  snprintf(ca, sizeof ca, "%s/discord-ca.pem", dirArte);
  if (access(ca, R_OK) != 0) ca[0] = 0;
  rede_discord_ca(ca);
  rede_preparar();
  if (!gfx_iniciar()) { printf("[tv] gfx_iniciar falhou\n"); return 1; }
  snprintf(dirRec, sizeof dirRec, "%s", dirArte);
  barra = strrchr(dirRec, '/');
  if (barra) *barra = 0;
  txt_iniciar(dirRec, (float)dw / NV_TELA_BASE_W);
  tex_escala((float)dw / NV_TELA_BASE_W);
  tex_iniciar(192);
  dados_caminho(cache, sizeof cache, "cache");
  tex_cache_dir(cache);
  gfx_icones_dir(dirArte);
  if (!app_iniciar(dirArte)) return 1;
  antes = SDL_GetTicks();
  while (rodando && !app_quer_sair()) {
    SDL_Event e;
    Uint32 agora;
    float dt;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) { rodando = 0; break; }
      if (e.type == SDL_WINDOWEVENT && (e.window.event == SDL_WINDOWEVENT_SHOWN || e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED))
        atualizacao_retomou();
      if (e.type == SDL_APP_DIDENTERFOREGROUND) atualizacao_retomou();
      texto_sistema_observar(&e);
#ifndef NV_TPK
      if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) e.key.keysym.sym = SDLK_AC_BACK;
#endif
      if ((e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) && e.key.keysym.scancode == (SDL_Scancode)NV_SCANCODE_BACK)
        e.key.keysym.sym = SDLK_AC_BACK;
      app_evento(&e);
    }
    agora = SDL_GetTicks();
    dt = (float)(agora - antes) / 1000.0f;
    if (dt > 0.1f) dt = 0.1f;
    antes = agora;
    texto_sistema_quadro();
    tex_bombear(3);
    video_bombear();
    app_atualizar(dt, agora);
    gfx_novo_quadro();
    tex_novo_quadro();
    gfx_sem_recorte();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    txt_novo_quadro();
    app_desenhar();
    SDL_GL_SwapWindow(win);
  }
  video_parar();
  dados_sincronizar();
  printf("[tv] fim\n");
  fflush(stdout);
  SDL_Quit();
  return 0;
}
