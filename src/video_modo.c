#include "video.h"
static int modoPedido;
void video_definir_modo_live(int modo) { modoPedido = modo >= 0 && modo <= 2 ? modo : 0; }
int  video_modo_live_consumir(void) { int m = modoPedido; modoPedido = 0; return m; }
