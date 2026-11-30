# TV

App nativa de IPTV para teles Samsung con Tizen. Solo canales en vivo y guía de programación (EPG).

Hecha para la Samsung UN32T4300 (Tizen 5.5) y compatible con otras Samsung.

## Qué hace

- Lee listas M3U (con o sin extensión en la dirección) y junta en un solo canal las entradas que comparten `tvg-id`, como opciones.
- Guía EPG en XMLTV (también `.gz`), tomada de la lista o de una dirección propia.
- Inicio con lo visto recientemente y partidos de fútbol en vivo o próximos.
- Guía con vista previa del canal en foco.
- Pósters de TMDB con tu propia clave.
- Escribir direcciones con el control, con un teclado conectado o desde el teléfono (código QR).
- Se actualiza sola desde las releases de este repositorio.

## Control remoto

| Botón | En el reproductor |
| --- | --- |
| OK | Muestra u oculta la barra del canal |
| OK dos veces | Lista de canales |
| ◀ ▶ | Programas anteriores y siguientes |
| CH+ / CH− y ▲ ▼ | Canal siguiente y anterior |
| 0-9 | Ir a un canal por número |
| PRE-CH | Canal anterior |
| ◀◀ / ▶▶ | Cambiar de opción del canal |
| A (rojo) | Aviso para un programa que no ha empezado |
| INFO | Descripción completa |
| GUIDE | Guía |

## Instalar

La primera vez se instala con Apps2Samsung usando el `.tpk` de la última release:

- `TV-x.y.z-NuvioTpk40.tpk`: teles 2018 a 2020 (Tizen 4 a 5.5).
- `TV-x.y.z-NuvioTpk.tpk`: teles 2024 en adelante (Tizen 8 y 9).

Después la app avisa sola cuando hay una versión nueva.
