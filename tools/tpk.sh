#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
source tools/ctr.sh
source tools/tpk/sdk.sh
RAIZ="$PWD"
CACHE="${TV_TPK_CACHE:-$HOME/.cache/tv-tpk}"
SAIDA=build/tpk
PACOTES="${TV_TPK_PACOTES:-NuvioTpk40 NuvioTpk}"
VER="${TV_VERSAO:-$(cat VERSION)}"
mkdir -p "$SAIDA" "$CACHE"

tpk_sdk

if [ ! -f "$CACHE/prefix/lib/libSDL2.a" ] || [ ! -f "$CACHE/prefix/lib/libSDL2_ttf.a" ] ||
   [ ! -f "$CACHE/prefix/lib/libwebp.a" ] || [ ! -f "$CACHE/prefix/lib/.sdlimage-webp" ] ||
   [ ! -f "$CACHE/prefix/lib/.ttf-freetype-externo" ]; then
  echo "[deps] SDL2, SDL2_image, SDL2_ttf, libwebp, freetype"
  mkdir -p "$CACHE/src"
  for u in https://github.com/libsdl-org/SDL/releases/download/release-2.30.9/SDL2-2.30.9.tar.gz \
           https://github.com/libsdl-org/SDL_image/releases/download/release-2.8.2/SDL2_image-2.8.2.tar.gz \
           https://github.com/libsdl-org/SDL_ttf/releases/download/release-2.22.0/SDL2_ttf-2.22.0.tar.gz \
           https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.4.0.tar.gz; do
    d="$CACHE/src/$(basename "$u" .tar.gz)"
    [ -d "$d" ] || curl -fsSL "$u" | tar xz -C "$CACHE/src"
  done
  d="$CACHE/src/freetype-2.13.3"
  [ -d "$d" ] || curl -fsSL https://download-mirror.savannah.gnu.org/releases/freetype/freetype-2.13.3.tar.xz | tar xJ -C "$CACHE/src"
  cp tools/tpk/deps.sh "$CACHE/deps.sh"
  ctr_run --rm --platform "$TPK_PLATFORM" -v "$CACHE:/w" "$TPK_IMAGE" sh /w/deps.sh
fi

echo "[1/3] libnuvio.so $VER"
ctr_run --rm --platform "$TPK_PLATFORM" -e TV_VERSAO="$VER" -e JOBS="${TV_BUILD_JOBS:-6}" \
  -v "$RAIZ":/work -v "$CACHE/prefix":/deps -w /work "$TPK_IMAGE" sh -c '
  set -e
  printf "%s\n" "-DNV_VERSAO=\\\"$TV_VERSAO\\\"" > /tmp/flags
  FLAGS="$CFLAGS -DNV_TPK -include src/tpk.h -fvisibility=hidden -Wno-unused-result @/tmp/flags -I/deps/include -I/deps/include/SDL2"
  KEY=$( { cat /tmp/flags; printf "%s" "$FLAGS"; } | sha256sum | cut -d" " -f1)
  O="build/tpk/objects/$KEY/common"; O40="build/tpk/objects/$KEY/tpk40"
  SOURCES=$(ls src/*.c | sort)
  make -s -f tools/native-objects.mk -j "$JOBS" CC=gcc OBJDIR="$O" SOURCES="$SOURCES" NATIVE_FLAGS="$FLAGS"
  OBJECTS=""
  for f in $SOURCES; do OBJECTS="$OBJECTS $O/${f%.c}.o"; done
  LIBS="-L/deps/lib -lSDL2_ttf -lSDL2_image -lwebpdemux -lwebp -lsharpyuv -lSDL2 -lfreetype /usr/lib/arm-linux-gnueabi/libz.a -lGLESv2 -ldl -lpthread -lm -lrt"
  gcc -shared -o build/tpk/libnuvio.so $OBJECTS -Wl,--no-undefined -Wl,-soname,libnuvio.so -Wl,--exclude-libs,ALL $LIBS
  echo "  libnuvio.so $(stat -c %s build/tpk/libnuvio.so) bytes"
  SOURCES40=$(grep -lE "NV_TPK40|rede_teto" src/*.c | sort)
  make -s -f tools/native-objects.mk -j "$JOBS" CC=gcc OBJDIR="$O40" SOURCES="$SOURCES40" NATIVE_FLAGS="$FLAGS -DNV_TPK40"
  OBJ40=""
  for f in $SOURCES; do
    if printf "%s\n" "$SOURCES40" | grep -qxF "$f"; then OBJ40="$OBJ40 $O40/${f%.c}.o"; else OBJ40="$OBJ40 $O/${f%.c}.o"; fi
  done
  gcc -shared -o build/tpk/libnuvio-tpk40.so $OBJ40 -Wl,--no-undefined -Wl,-soname,libnuvio.so -Wl,--exclude-libs,ALL -Wl,--hash-style=both $LIBS
  echo "  libnuvio-tpk40.so $(stat -c %s build/tpk/libnuvio-tpk40.so) bytes"
  L40=build/tpk/libnuvio-tpk40.so
  if readelf -lW "$L40" | grep -qE "^\s*TLS\s"; then echo "libnuvio-tpk40.so con PT_TLS" >&2; exit 1; fi
  if readelf -rW "$L40" | grep -qE "R_ARM_TLS_"; then echo "libnuvio-tpk40.so con R_ARM_TLS" >&2; exit 1; fi
  if readelf -sW --dyn-syms "$L40" | grep -q "__tls_get_addr"; then echo "libnuvio-tpk40.so llama __tls_get_addr" >&2; exit 1; fi
  for L in build/tpk/libnuvio.so "$L40"; do
    for f in $(grep -rhoE "DllImport\(\"libnuvio.so\"\)\] static extern [a-z]+ nv_[a-z0-9_]+" tizen-tpk/*.cs tizen-tpk/NuvioTpk40/*.cs | awk "{print \$NF}" | sort -u); do
      objdump -T "$L" | grep -qE " $f\$" || { echo "$L no exporta $f" >&2; exit 1; }
    done
  done
'

echo "[2/3] paquetes"
export DOTNET_ROOT="${DOTNET_ROOT:-$HOME/.dotnet}" PATH="${DOTNET_ROOT:-$HOME/.dotnet}:$PATH" DOTNET_CLI_TELEMETRY_OPTOUT=1
rm -f "$SAIDA"/*.tpk
for p in $PACOTES; do
  H=tizen-tpk/$p
  rm -rf "$H/lib" "$H/res"
  mkdir -p "$H/lib" "$H/res" "$H/shared/res"
  if [ "$p" = NuvioTpk40 ]; then cp "$SAIDA/libnuvio-tpk40.so" "$H/lib/libnuvio.so"; else cp "$SAIDA/libnuvio.so" "$H/lib/"; fi
  cp -R deploy/app/art "$H/res/art"
  cp -R deploy/app/fonts "$H/res/fonts"
  cp -R deploy/app/licencas "$H/res/licencas"
  printf '%s' "$VER" > "$H/res/versao.txt"
  [ "$p" = NuvioTpk40 ] || cp tizen-tpk/silencio.mp4 "$H/res/"
  cp deploy/app/tizen/icon.png "$H/shared/res/$p.png"
  mkdir -p "$SAIDA/manifests/$p"
  MAN="$RAIZ/$SAIDA/manifests/$p/tizen-manifest.xml"
  sed "s/ version=\"[^\"]*\">/ version=\"$VER\">/" "$H/tizen-manifest.xml" > "$MAN"
  [ ! -d "$H/bin/Release" ] || find "$H/bin/Release" -type f -name '*.tpk' -delete
  dotnet build "$H/$p.csproj" -c Release -nologo -v q -p:TizenManifestFile="$MAN"
  T=$(find "$H/bin/Release" -name '*.tpk' | head -1)
  [ -n "$T" ] || { echo "$p: dotnet no generó .tpk" >&2; exit 1; }
  cp "$T" "$SAIDA/TV-$VER-$p.tpk"
done

echo "[3/3] revisión"
for T in "$SAIDA"/*.tpk; do
  L=$(unzip -l "$T")
  grep -qE " lib/libnuvio.so$" <<<"$L" || { echo "$T sin lib/libnuvio.so" >&2; exit 1; }
  grep -qE " res/art/tv_logo.png$" <<<"$L" || { echo "$T sin res/art" >&2; exit 1; }
  echo "  $T ($(du -h "$T" | cut -f1))"
done
cp "$SAIDA/libnuvio.so" "$SAIDA/libnuvio-$VER-tpk-arm.so"
cp "$SAIDA/libnuvio-tpk40.so" "$SAIDA/libnuvio-$VER-tpk40-arm.so"
