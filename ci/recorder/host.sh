#!/usr/bin/env bash
# host.sh, проверка собранных synapse-recorder и synapse-recorder-desktop
# Copyright (c) 2021-2026 Елчинян Арен Артурович
# Архитектура amd64, Linux, musl и Wayland
# Подсистема проверки записи экрана, общедоступный
set -euo pipefail
umask 077
ulimit -c 0
here=$(cd "$(dirname "$0")" && pwd)
root=$(realpath "$here/../..")
build=${BUILD_ROOT:-$root/pkgs/.work}
engine=$build/synapse-recorder
studio=$build/synapse-recorder-desktop
objects=${1:-$engine}
export GRAB=${2:-$studio/payload/usr/libexec/recorder-grab}
test -x "$GRAB"
ff=$engine/$(jq -er .source_directory "$root/pkgs/synapse-recorder/port.json")
xml=$studio/wlr-screencopy-unstable-v1.xml
if [[ ! -f $xml ]]; then
    xml=$(find "$build/labwc" -path '*/protocol/wlr-screencopy-unstable-v1.xml' -print -quit)
fi

# Каждый тест работает на своём сервере без доступа к рабочему столу
unset WAYLAND_SOCKET WAYLAND_DISPLAY DISPLAY
tmp=$(mktemp -d "$build/.rec.XXXXXX")
server=
cleanup() {
    if [[ -n $server ]]; then
        kill "$server" 2>/dev/null || true
        wait "$server" || true
        server=
    fi
}
trap 'cleanup; rm -rf -- "$tmp"' EXIT
export TMPDIR=$tmp XDG_RUNTIME_DIR=$tmp
wayland-scanner server-header "$xml" "$tmp/test-server.h"
gcc -Wall -Wextra -Werror -I"$tmp" "$here/wayland.c" "$studio/screencopy.c" \
    -lwayland-server -o "$tmp/display"

# Перелинковка тех же объектов с запуском помощника из сборочного каталога
# Индикатор REC в сеансе хоста оставляем нетронутым
cat >"$tmp/path.c" <<'EOF'
#define _GNU_SOURCE
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
int __wrap_execv(const char *prog, char *const argv[]) {
    const char *path = !strcmp(prog, "/usr/libexec/recorder-grab") ? getenv("GRAB") : prog;
    return execve(path, argv, environ);
}
void __wrap_recording_state(char state) {
    (void)state;
}
EOF
musl-gcc -static -no-pie "$objects"/{mini,h264,control,tui,media,image,stills,camera,recorder,io,movie}.o \
    "$tmp/path.c" -Wl,--wrap=execv,--wrap=recording_state -Wl,--start-group \
    "$ff/libavformat/libavformat.a" "$ff/libavcodec/libavcodec.a" \
    "$ff/libswscale/libswscale.a" "$ff/libavutil/libavutil.a" \
    -Wl,--end-group "$build/zlib/payload/usr/lib/libz.a" -lm -lpthread -o "$tmp/recorder"

check() {
    local scenario=$1 seconds=$2 rc=0 file=$tmp/$1.mp4
    local limit=(timeout 90)
    if [[ $scenario == interrupted ]]; then
        limit=(timeout --signal=KILL 5)
    fi
    export WAYLAND_DISPLAY=$scenario
    "$tmp/display" "$scenario" "$scenario" >"$tmp/server-log" &
    server=$!
    for ((i=0; i<100; i++)); do
        [[ -S $tmp/$scenario ]] && break
        sleep .02
    done
    test -S "$tmp/$scenario"
    "${limit[@]}" env LD_LIBRARY_PATH="$build/labwc/sdk/usr/lib" "$tmp/recorder" record "$file" \
        --screen wayland --fps 15 --seconds "$seconds" >"$tmp/out" 2>"$tmp/err" || rc=$?
    cleanup
    echo "$scenario rc=$rc"
    cat "$tmp/err"
    if [[ $scenario == never ]]; then
        test "$rc" = 1
        test ! -e "$file"
        grep -q 'Cannot capture display' "$tmp/err"
        return
    fi
    grep -q 'transport=shared' "$tmp/err"
    if [[ $scenario == stall ]]; then
        test "$rc" = 1
        grep -q 'did not return a frame' "$tmp/err"
    elif [[ $scenario == interrupted ]]; then
        test "$rc" = 137
        ffprobe -v error -show_entries stream=duration -of csv=p=0 "$file" |
            awk 'END {exit !($1 >= 2 && $1 <= 5)}'
    else
        test "$rc" = 0
        ffprobe -v error -show_entries stream=duration -of csv=p=0 "$file" |
            awk -v t="$seconds" 'END {exit !($1 > t-.3 && $1 < t+.3)}'
    fi
    # Принимаем только декодируемую дорожку с меняющимися кадрами
    ffmpeg -v error -xerror -i "$file" -f framemd5 - |
        awk '/^0,/ {frames[$NF]++} END {exit length(frames)<2}'
}
check resize 3
check fault 3
check slow 9
check never 3
check interrupted 20
check stall 25
if [[ ${LONG_RECORDING:-0} == 1 ]]; then
    check full 65
fi
