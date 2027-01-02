#!/bin/bash
# Запуск в тестовой сессии Wayland, Linux ABI x86_64. Только для обычного пользователя.
set -euo pipefail
if [[ $# -lt 3 || $EUID == 0 ]]; then
    echo "Usage: $0 FIREFOX_DIRECTORY RUNTIME_DIRECTORY CODEC_DIRECTORY [URL ...]" >&2
    exit 2
fi
F=$1 P=$2 C=$3
shift 3
for dir in "$F" "$P" "$C"; do
    [[ $dir == /* && $dir != *:* && -d $dir ]] || exit 2
done
test -x "$F/firefox"
test -r "$P/compat/libgtk-3.so.0"
test -r "$P/lib/libc.so.6"
test -r "$P/etc/fonts/fonts.conf"
test -x /lib64/ld-linux-x86-64.so.2
test -r "$C/libavcodec.so.61"
test -r "$C/libavutil.so.59"
: "${XDG_RUNTIME_DIR:?Start a Wayland session first}"
export WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-wayland-0}
socket=$WAYLAND_DISPLAY
[[ $socket == /* ]] || socket=$XDG_RUNTIME_DIR/$socket
for i in {1..60}; do
    test -S "$socket" && break
    sleep 1
done
test -S "$socket" || { echo "Wayland socket unavailable" >&2; exit 5; }
profile=$(mktemp -d "$HOME/firefox-test.XXXXXXXX")
printf 'Test profile: %s\n' "$profile"
echo 'user_pref("datareporting.healthreport.uploadEnabled", false);' > "$profile/user.js"
export XDG_SESSION_TYPE=wayland MOZ_ENABLE_WAYLAND=1 GDK_BACKEND=wayland
export XDG_DATA_DIRS="$P/share:/usr/share" GSETTINGS_SCHEMA_DIR="$P/share/glib-2.0/schemas"
export FONTCONFIG_PATH="$P/etc/fonts" FONTCONFIG_FILE="$P/etc/fonts/fonts.conf"
export LD_LIBRARY_PATH="$F:$C:$P/extra:$P/graphics:$P/lib:$P/compat"
exec "$F/firefox" --no-remote --profile "$profile" "$@"
