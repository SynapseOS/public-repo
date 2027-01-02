#!/bin/bash
# Публичная проверка Firefox для SynapseOS Desktop, Linux ABI x86_64.
# Исходные архивы предоставляются локально. Публикация не выполняется.
set -euo pipefail
if [[ $# != 3 || $(uname -m) != x86_64 ]]; then
    echo "Usage: $0 firefox-162.0.2.tar.xz ffmpeg-7.1.2.tar.xz NEW_DIRECTORY" >&2
    exit 2
fi
firefox=$(realpath -e "$1")
ffmpeg=$(realpath -e "$2")
check() {
    printf '%s  %s\n' "$1" "$2" | sha256sum -c -
}
check e5729d5ced6e931f7c3a9d3cb0918573c649acf23118e8c126e5fc8cbf15781e "$firefox"
check 089bc60fb59d6aecc5d994ff530fd0dcb3ee39aa55867849a2bbc4e555f9c304 "$ffmpeg"
mkdir -- "$3"
cd -- "$3"
tar -xf "$firefox" --no-same-owner
test -x firefox/firefox
tar -xf "$ffmpeg" --no-same-owner
mkdir codecs
cd ffmpeg-7.1.2
./configure --disable-autodetect --disable-everything --disable-programs \
    --disable-doc --disable-avformat --disable-avfilter --disable-swscale \
    --disable-swresample --disable-avdevice --disable-network --disable-static \
    --enable-shared --enable-pic --enable-decoder=h264,aac --enable-parser=h264,aac \
    --disable-debug
make -j"${JOBS:-4}"
cp -L libavcodec/libavcodec.so.61 libavutil/libavutil.so.59 ../codecs/
strip --strip-unneeded ../codecs/*.so.*
cp COPYING.LGPLv2.1 ../codecs/
