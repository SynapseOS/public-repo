#!/bin/bash
# Дополнительная сборка для проприетарного EGL. Запускать после сборки
# mindustry-desktop, чтобы использовать те же проверенные исходники и JNI.
set -euo pipefail
port=$(cd "$(dirname "$0")" && pwd)
pkgs=${port%/*}
root=${BUILD_ROOT:-$pkgs/.work}
sdk=${SDK:-$pkgs/../.sdk}
work=$root/mindustry-desktop
jdk=${JAVA_HOME:-/usr/lib/jvm/default-java}
out=$(realpath -m "${1:?укажите каталог сборки}")
jobs=${JOBS:-4}
dest=$out/payload/usr/share/games/mindustry/nvidia
mkdir -p "$dest" "$out/natives" "$out/tmp"
export TMPDIR="$out/tmp"
umask 022

# Cобираем тот же SDL-бэкенд для glibc, без зависимости от OSMesa.
src=$out/SDL2-2.30.11
if [[ ! -d $src ]]; then
    printf '8b8d4aef2038533da814965220f88f77d60dfa0f32685f80ead65e501337da7f  %s\n' \
        "$root/sdl2/SDL2.tar.gz" | sha256sum --check
    tar -xf "$root/sdl2/SDL2.tar.gz" -C "$out"
    patch --batch --fuzz=0 -d "$src" -p1 -i "$pkgs/sdl2/patches/synapse-build.patch"
fi
video=$src/src/video/offscreen
cp "$port/SDL_synapsevideo.c" "$video/SDL_offscreenvideo.c"
cp "$pkgs/sdl2/synapse-wayland.inc" "$root/weston/build/protocol/xdg-shell-client-protocol.h" "$video/"
cp "$root/weston/build/protocol/xdg-shell-protocol.c" "$video/synapse-xdg-shell-protocol.c"
flags="-D_GNU_SOURCE -DSDL_VIDEO_OPENGL=1 -DSYNAPSE_EGL_ONLY"
flags+=" -idirafter $sdk/include -idirafter $sdk/apps/apps/nano-x/upstream/src/drivers"
libs="-Wl,--no-as-needed -lEGL -lGL -lgbm -lwayland-client -lwayland-cursor -lxkbcommon"
cmake -S "$src" -B "$out/sdl" -G Ninja -DCMAKE_C_FLAGS="$flags" \
    -DCMAKE_SHARED_LINKER_FLAGS="$libs" -DCMAKE_BUILD_TYPE=Release \
    -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF -DSDL_TESTS=OFF -DSDL_X11=OFF \
    -DSDL_WAYLAND=OFF -DSDL_KMSDRM=OFF -DSDL_DIRECTFB=OFF -DSDL_OPENGL=ON \
    -DSDL_OPENGLES=OFF -DSDL_VULKAN=OFF -DSDL_OFFSCREEN=ON -DSDL_ALSA=OFF \
    -DSDL_PULSEAUDIO=OFF -DSDL_PIPEWIRE=OFF -DSDL_JACK=OFF -DSDL_SNDIO=OFF \
    -DSDL_OSS=ON -DSDL_UDEV=OFF -DSDL_HIDAPI=OFF -DSDL_DUMMYVIDEO=OFF \
    -DSDL_JOYSTICK=OFF -DSDL_HAPTIC=OFF -DSDL_IBUS=OFF -DSDL_FCITX=OFF \
    -DSDL_DBUS=OFF -DSDL_LIBUSB=OFF -DSDL_LIBUDEV=OFF
cmake --build "$out/sdl" --target SDL2 -j"$jobs"
install -m 644 "$out/sdl/libSDL2-2.0.so.0" "$dest/"

# JNI и звук повторяют сборку Synapse. Для GL нужен GLEW_EGL, иначе
# glewInit ищет GLX-дисплей, хотя контекст игры создан через EGL.
cflags=(-O2 -fPIC -I"$work/jni-headers" -I"$work/jni-headers/linux")
build_jni() {
    local name=$1 file obj
    shift
    local objs=()
    for file in "${sources[@]}"; do
        obj=$out/${file##*/}.o
        if [[ $file -nt $obj || $port/build-nvidia.sh -nt $obj ]]; then
            local cc=gcc
            [[ $file == *.cpp ]] && cc=g++
            "$cc" "${cflags[@]}" "${flags[@]}" -c "$file" -o "$obj"
        fi
        objs+=("$obj")
    done
    g++ -shared -Wl,--no-undefined -Wl,-soname,"$name" "${objs[@]}" "$@" \
        -lm -pthread -ldl -o "$out/natives/$name"
}
glew=$work/glew/glew-2.2.0
flags=(-DGLEW_EGL -DGLEW_STATIC -DGLEW_NO_GLU -I"$work/sdl-jni" -I"$glew/include"
       -I"$out/sdl/include/SDL2" -I"$out/sdl/include-config-release/SDL2")
# Отдельная копия JNI только для сборки EGL NVIDIA.
glsrc="$work/sdl-jni/arc_backend_sdl_jni_SDLGL.cpp"
test "$(grep -Fc 'return glCheckFramebufferStatus(target);' "$glsrc")" -eq 1
test "$(grep -Fc '#include "GL/glew.h"' "$glsrc")" -eq 1
sed -e '/#include "GL\/glew.h"/a #include "nvidia-fbo.h"' \
    -e 's/return glCheckFramebufferStatus(target);/return synapse_check_framebuffer(target);/' \
    "$glsrc" >"$out/arc_backend_sdl_jni_SDLGL.cpp"
flags+=(-I"$port")
sources=("$glew/src/glew.c" "$work/sdl-jni/arc_backend_sdl_jni_SDL.cpp" "$out/arc_backend_sdl_jni_SDLGL.cpp")
build_jni libsdl-arc64.so "$dest/libSDL2-2.0.so.0" -lGL -lEGL

soloud=$work/soloud-eb83070e62e9edd3acc46cebbe345803c842620b
flags=(-DWITH_OSS -DSOLOUD_MAX_VOICE_COUNT=100 -I"$work/arc-jni" -I"$work"
       -I"$soloud/include" -I"$soloud/src/audiosource/wav")
sources=("$work/arc-jni/"*.cpp "$port/soloud_synapse.cpp"
         "$soloud"/src/{core,audiosource/wav,filter}/*.cpp "$soloud"/src/audiosource/wav/stb_vorbis.c)
build_jni libarc64.so

ft=$work/freetype-2.15.0
flags=(-DFT2_BUILD_LIBRARY -I"$ft/include" -I"$work/freetype-jni")
sources=("$work/freetype-jni/"*.cpp)
for file in base/ftsystem base/ftinit base/ftdebug base/ftbase base/ftbbox base/ftglyph base/ftbitmap \
    base/ftstroke base/ftmm truetype/truetype sfnt/sfnt smooth/smooth autofit/autofit gzip/ftgzip psnames/psnames; do
    sources+=("$ft/src/$file.c")
done
build_jni libarc-freetype64.so

# Сохраняем проверки версии и классов клиента в штатном Java-агенте.
mkdir -p "$out/agent"
cp -r "$work/agent"/{META-INF,compat} "$out/agent/"
cp -r "$work/agent/compat/mindustry" "$out/natives/"
"$jdk/bin/javac" -J-XX:-UsePerfData -J-Djava.io.tmpdir="$TMPDIR" \
    --release 17 -Xlint:all -Werror -d "$out/agent" "$port/Compatibility.java"
pack_jar() {
    (cd "$1"
     TZ=UTC find . -type f -exec touch -t 198001010000 {} +
     find . -type f -printf '%P\n' | LC_ALL=C sort | TZ=UTC zip -X -q "$2" -@)
}
pack_jar "$out/agent" "$dest/synapse-compat.jar"
pack_jar "$out/natives" "$dest/synapse-natives.jar"

# Java 21 из Debian 13. Не подмешиваем системную JVM или модули musl.
if [[ ! -e $out/jre ]]; then
    modules=java.base,java.desktop,java.naming,java.instrument
    modules+=,jdk.unsupported,jdk.crypto.ec,jdk.zipfs
    "$jdk/bin/jlink" -J-XX:-UsePerfData -J-Djava.io.tmpdir="$TMPDIR" \
        --module-path "$jdk/jmods" --add-modules "$modules" --strip-debug \
        --no-header-files --no-man-pages --compress=zip-6 --output "$out/jre"
fi
mkdir -p "$dest/jre"
cp -RL "$out/jre/." "$dest/jre/"
install -Dm 644 "$pkgs/mindustry/launcher.lua" "$out/payload/usr/libexec/mindustry/launcher.lua"
install -m 755 "$port/nvidia-java" "$dest/java"
chmod -R a+rX "$out/payload"
