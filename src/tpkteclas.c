// Ver tpkteclas.h.
#include "tpkteclas.h"
#include "layout.h"
#include <stdio.h>
#include <string.h>

int tpkteclas_evento(const char *nome, int apertou, SDL_Event *e) {
  // Mesma traducao do .wgt (tools/tizen-shell.html), para os dois pacotes da
  // Samsung se comportarem igual. Nomes: developer.samsung.com/smarttv/develop/
  // tizen-net-tv/guides/user-interaction.html
  //  - toda tecla de play/pause vira SDLK_PAUSE (player.c alterna e poe o foco
  //    no Play; o app nao tem "so pausar"), inclusive XF86PlayBack, que e o
  //    play/pause do Smart Remote 2021+;
  //  - Stop volta; retroceder/avancar viram as setas (seek do player);
  //  - a azul vira "s" (Salvos), vermelha/verde abrem o painel de log (F9).
  static const struct { const char *n; SDL_Keycode k; } T[] = {
    { "Up", SDLK_UP }, { "Down", SDLK_DOWN }, { "Left", SDLK_LEFT }, { "Right", SDLK_RIGHT },
    { "Return", SDLK_RETURN }, { "KP_Enter", SDLK_RETURN }, { "Select", SDLK_RETURN },
    { "XF86Back", SDLK_AC_BACK }, { "Escape", SDLK_AC_BACK }, { "BackSpace", SDLK_BACKSPACE },
    { "XF86PlayBack", SDLK_PAUSE }, { "XF86AudioPlay", SDLK_PAUSE }, { "XF86AudioPause", SDLK_PAUSE },
    { "XF86AudioPlayPause", SDLK_PAUSE }, { "XF86AudioStop", SDLK_STOP },
    { "XF86AudioRewind", SDLK_F13 }, { "XF86AudioForward", SDLK_F14 },
    { "XF86AudioNext", SDLK_F14 }, { "XF86AudioPrev", SDLK_F13 },
    { "XF86NextChapter", SDLK_F14 }, { "XF86PreviousChapter", SDLK_F13 },
    { "XF86RaiseChannel", SDLK_F7 }, { "XF86LowerChannel", SDLK_F8 },
    { "XF86ChannelGuide", SDLK_F10 }, { "XF86ChannelList", SDLK_F11 },
    { "XF86PreviousChannel", SDLK_F12 }, { "XF86PreCh", SDLK_F12 }, { "XF86ChannelPrevious", SDLK_F12 },
    { "XF86Red", SDLK_F1 }, { "XF86Green", SDLK_F2 }, { "XF86Yellow", SDLK_F3 }, { "XF86Blue", SDLK_F4 },
    { "XF86Info", SDLK_F6 }, { "Minus", SDLK_MINUS }, { "Delete", SDLK_BACKSPACE },
    { "Tab", SDLK_TAB }, { "Home", SDLK_HOME }, { "End", SDLK_END },
    { "Prior", SDLK_PAGEUP }, { "Next", SDLK_PAGEDOWN },
  };
  static const struct { const char *n; const char *t; } S[] = {
    { "space", " " }, { "period", "." }, { "comma", "," }, { "slash", "/" }, { "colon", ":" }, { "semicolon", ";" },
    { "minus", "-" }, { "underscore", "_" }, { "equal", "=" }, { "question", "?" }, { "ampersand", "&" },
    { "at", "@" }, { "numbersign", "#" }, { "percent", "%" }, { "plus", "+" }, { "exclam", "!" },
    { "asterisk", "*" }, { "parenleft", "(" }, { "parenright", ")" }, { "bracketleft", "[" },
    { "bracketright", "]" }, { "asciitilde", "~" }, { "dollar", "$" }, { "apostrophe", "'" },
    { "quotedbl", "\"" }, { "less", "<" }, { "greater", ">" }, { "bar", "|" }, { "backslash", "\\" },
    { "braceleft", "{" }, { "braceright", "}" }, { "asciicircum", "^" }, { "grave", "`" },
    { "KP_Decimal", "." }, { "KP_Divide", "/" }, { "KP_Multiply", "*" }, { "KP_Subtract", "-" }, { "KP_Add", "+" },
  };
  SDL_Keycode k = SDLK_UNKNOWN;
  size_t i;
  if (!nome || !e) return 0;
  for (i = 0; i < sizeof T / sizeof T[0]; i++)
    if (!strcmp(nome, T[i].n)) { k = T[i].k; break; }
  if (k == SDLK_UNKNOWN && nome[0] >= '0' && nome[0] <= '9' && !nome[1]) k = (SDL_Keycode)nome[0];
  if (k == SDLK_UNKNOWN && ((nome[0] >= 'a' && nome[0] <= 'z') || (nome[0] >= 'A' && nome[0] <= 'Z')) && !nome[1]) {
    if (!apertou) return 0;
    SDL_zero(*e);
    e->type = SDL_TEXTINPUT;
    e->text.text[0] = nome[0];
    e->text.text[1] = 0;
    return 1;
  }
  for (i = 0; k == SDLK_UNKNOWN && i < sizeof S / sizeof S[0]; i++)
    if (!strcmp(nome, S[i].n)) {
      if (!apertou) return 0;
      SDL_zero(*e);
      e->type = SDL_TEXTINPUT;
      snprintf(e->text.text, sizeof e->text.text, "%s", S[i].t);
      return 1;
    }
  if (k == SDLK_UNKNOWN && !strncmp(nome, "KP_", 3) && nome[3] >= '0' && nome[3] <= '9' && !nome[4]) k = (SDL_Keycode)nome[3];
  if (k == SDLK_UNKNOWN) {
    static const struct { const char *n; const char *t; } L[] = {
      { "ntilde", "ñ" }, { "Ntilde", "ñ" }, { "aacute", "á" }, { "Aacute", "á" }, { "eacute", "é" },
      { "Eacute", "é" }, { "iacute", "í" }, { "Iacute", "í" }, { "oacute", "ó" }, { "Oacute", "ó" },
      { "uacute", "ú" }, { "Uacute", "ú" }, { "udiaeresis", "ü" }, { "Udiaeresis", "ü" },
      { "ccedilla", "ç" }, { "Ccedilla", "ç" }, { "atilde", "ã" }, { "otilde", "õ" },
      { "acircumflex", "â" }, { "ecircumflex", "ê" }, { "ocircumflex", "ô" },
    };
    for (i = 0; i < sizeof L / sizeof L[0]; i++)
      if (!strcmp(nome, L[i].n)) {
        if (!apertou) return 0;
        SDL_zero(*e);
        e->type = SDL_TEXTINPUT;
        snprintf(e->text.text, sizeof e->text.text, "%s", L[i].t);
        return 1;
      }
  }
  if (k == SDLK_UNKNOWN) {
    printf("[tecla] tpk sem mapa: %s\n", nome);
    fflush(stdout);
    return 0;
  }
  SDL_zero(*e);
  e->type = apertou ? SDL_KEYDOWN : SDL_KEYUP;
  e->key.state = apertou ? SDL_PRESSED : SDL_RELEASED;
  e->key.keysym.sym = k;
  e->key.keysym.scancode = SDL_GetScancodeFromKey(k);
  // A AZUL do controle e a AZUL do app, nao a letra "s".
  return 1;
}
