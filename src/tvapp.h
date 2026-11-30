#ifndef TV_APP_H
#define TV_APP_H

#include <SDL2/SDL.h>

#define K_CHUP SDLK_F7
#define K_CHDN SDLK_F8
#define K_GUIA SDLK_F10
#define K_LISTA SDLK_F11
#define K_PRECH SDLK_F12
#define K_INFO SDLK_F6
#define K_A SDLK_F1
#define K_B SDLK_F2
#define K_C SDLK_F3
#define K_D SDLK_F4
#define K_RW SDLK_F13
#define K_FF SDLK_F14

int app_iniciar(const char *dirArte);
void app_evento(const SDL_Event *e);
void app_atualizar(float dt, Uint32 agora);
void app_desenhar(void);
int app_quer_sair(void);
void ui_arte_dir(const char *d);

#endif
