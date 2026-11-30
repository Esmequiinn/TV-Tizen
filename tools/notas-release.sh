#!/bin/bash
set -euo pipefail
VER="$1"
APP="$2"
PREV=$(git tag --list 'v*' --sort=-v:refname | grep -vx "v$VER" | head -1 || true)
RANGO="HEAD"
[ -n "$PREV" ] && RANGO="$PREV..HEAD"
ORDEM=(Agregado Mejorado Arreglado Quitado Cambios)
declare -A SEC=()
for s in "${ORDEM[@]}"; do SEC[$s]=""; done

categoria() {
  local t
  t=$(printf '%s' "$1" | tr '[:upper:]' '[:lower:]')
  case "$t" in
    arregl*|corrig*|fix*|solucion*|*" ya no "*|*error*|*falla*) echo Arreglado ;;
    quit*|elimin*|remuev*|remov*) echo Quitado ;;
    mejor*|optimiz*|"más rápid"*|acelera*) echo Mejorado ;;
    agreg*|añad*|nuev*|soporte*) echo Agregado ;;
    *) echo Cambios ;;
  esac
}

agregar() {
  local cat="$1" txt="$2"
  txt="$(printf '%s' "${txt:0:1}" | tr '[:lower:]' '[:upper:]')${txt:1}"
  SEC[$cat]+="- $txt"$'\n'
}

while IFS= read -r -d $'\x1e' c; do
  c="${c#$'\n'}"
  subj=$(printf '%s\n' "$c" | head -1)
  [ -n "$subj" ] || continue
  explicitos=0
  while IFS= read -r l; do
    if [[ "$l" =~ ^-?[[:space:]]*(Agregado|Mejorado|Arreglado|Quitado|Cambios):[[:space:]]*(.+)$ ]]; then
      agregar "${BASH_REMATCH[1]}" "${BASH_REMATCH[2]}"
      explicitos=1
    fi
  done < <(printf '%s\n' "$c")
  [ "$explicitos" = 1 ] && continue
  case "$subj" in *README*|*Readme*|Docs*|CI*|Build:*|"Merge "*) continue ;; esac
  agregar "$(categoria "$subj")" "$subj"
done < <(git log --no-merges --format='%s%n%b%x1e' "$RANGO")

echo "## Novedades de $APP $VER"
echo
hay=0
for s in "${ORDEM[@]}"; do
  [ -n "${SEC[$s]}" ] || continue
  hay=1
  case "$s" in Cambios) titulo="Otros cambios" ;; *) titulo="$s" ;; esac
  echo "### $titulo"
  printf '%s\n' "${SEC[$s]}"
done
[ "$hay" = 1 ] || { echo "- Ajustes internos y mantenimiento."; echo; }

cat <<NOTAS
## Notas de instalación

**Qué archivo descargar**

| Tele | Tizen | Archivo |
| --- | --- | --- |
| 2018 a 2020 | 4.0 a 5.5 | \`$APP-$VER-NuvioTpk40.tpk\` |
| 2024 en adelante | 8 y 9 | \`$APP-$VER-NuvioTpk.tpk\` |

**Si ya tienes la app instalada** no hace falta nada: la app avisa sola que hay versión nueva y se actualiza desde la tele.

**Primera instalación con Apps2Samsung**

1. En la tele abre **Apps**, marca **1 2 3 4 5** con el control y activa **Modo desarrollador**. En **IP de PC host** escribe la IP de la computadora o el teléfono donde vas a usar Apps2Samsung, acepta y reinicia la tele (mantén presionado el botón de encendido hasta que se apague y vuelva a prender).
2. Descarga Apps2Samsung desde https://github.com/Apps2Samsung/Apps2Samsung (Windows, macOS, Linux, Android o iPhone). La computadora o el teléfono debe estar en la misma red Wi-Fi que la tele.
3. Abre Apps2Samsung y elige tu tele: búscala en la red o escribe su IP (está en la configuración de red de la tele).
4. Elige el archivo \`.tpk\` que descargaste de esta página.
5. La primera vez te pide iniciar sesión con una cuenta Samsung para crear el certificado de tu tele; después ya no.
6. Instala. Al terminar, **$APP** aparece en la lista de Apps de la tele.
NOTAS
