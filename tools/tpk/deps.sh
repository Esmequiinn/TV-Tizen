export TMPDIR="${TMPDIR:-/tmp}"
TMPDIR="${TMPDIR%/}"
set -e
P=/w/prefix; mkdir -p $P
HOST=
[ "${NUVIO_TPK_CROSS:-0}" != 1 ] || HOST=--host=arm-linux-gnueabi
cd /w/src/SDL2-2.30.9
[ -f $P/lib/libSDL2.a ] || { ./configure $HOST -q --prefix=$P --enable-static --disable-shared --disable-audio --disable-video-x11 --disable-video-wayland --disable-video-kmsdrm --disable-video-vulkan --disable-video-opengl --disable-video-opengles --disable-joystick --disable-haptic --disable-sensor --disable-hidapi --disable-pulseaudio --disable-alsa --disable-dbus --disable-ime --disable-ibus --disable-fcitx --disable-libudev --disable-video-rpi --disable-render --disable-sndio --disable-pipewire --disable-jack --disable-esd --disable-arts --disable-nas --disable-oss && make -j6 >/dev/null && make install >/dev/null; } || exit 1
export PKG_CONFIG_PATH=$P/lib/pkgconfig PATH=$P/bin:$PATH
cd /w/src/libwebp-1.4.0
[ -f $P/lib/libwebp.a ] || { ./configure $HOST -q --prefix=$P --enable-static --disable-shared --enable-libwebpdemux --disable-libwebpmux --disable-libwebpdecoder --disable-gl --disable-sdl --disable-png --disable-jpeg --disable-tiff --disable-gif --disable-wic && make -j6 >/dev/null && make install >/dev/null; } || exit 1
cd /w/src/SDL2_image-2.8.2
[ -f $P/lib/libSDL2_image.a ] && [ -f $P/lib/.sdlimage-webp ] || { make distclean >/dev/null 2>&1; ./configure $HOST -q --prefix=$P --enable-static --disable-shared --enable-stb-image --disable-jpg-shared --disable-png-shared --enable-webp --disable-webp-shared --disable-avif --disable-jxl --disable-tif --disable-qoi && make -j6 >/dev/null && make install >/dev/null && touch $P/lib/.sdlimage-webp; } || exit 1
cd /w/src/freetype-2.13.3
[ -f $P/lib/libfreetype.a ] || { ./configure $HOST -q --prefix=$P --enable-static --disable-shared --without-zlib --without-bzip2 --without-png --without-brotli --without-harfbuzz && make -j6 >/dev/null && make install >/dev/null; } || exit 1
cd /w/src/SDL2_ttf-2.22.0
[ -f $P/lib/libSDL2_ttf.a ] && [ -f $P/lib/.ttf-freetype-externo ] || { make distclean >/dev/null 2>&1; touch aclocal.m4; touch configure Makefile.in; ./configure $HOST -q --prefix=$P --enable-static --disable-shared --disable-freetype-builtin --disable-harfbuzz && make -j6 >/dev/null && make install >/dev/null && touch $P/lib/.ttf-freetype-externo; } || exit 1
ls -la $P/lib/*.a
