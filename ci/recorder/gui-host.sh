#!/usr/bin/env bash
# gui-host.sh, проверка запуска записи, отмены и диагностики Qt
# Copyright (c) 2021-2026 Елчинян Арен Артурович
# Архитектура amd64, Linux, musl и Qt. Общедоступный тест
set -euo pipefail
umask 077
ulimit -c 0
df -h . /tmp
export ROOT=$(realpath "$(dirname "$0")/../..")
export BUILD_ROOT=${BUILD_ROOT:-$ROOT/pkgs/.work}
export SDK=${SDK:-$ROOT/.sdk}
export TARGET_ARCH=x86_64
export CC=$SDK/apps/apps/common/musl-cc
tmp=$(mktemp -d "$BUILD_ROOT/.studio.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
unset WAYLAND_DISPLAY WAYLAND_SOCKET DISPLAY
export HOME=$tmp XDG_RUNTIME_DIR=$tmp XDG_CONFIG_HOME=$tmp TMPDIR=$tmp
export QT_PLUGIN_PATH=$BUILD_ROOT/qt6-base/payload/usr/lib/qt6/plugins QT_QPA_PLATFORM=offscreen
export QT_QPA_FONTDIR=/usr/share/fonts/truetype/dejavu
export RUNNER=$tmp/fake
cat >"$RUNNER" <<'SCRIPT'
#!/bin/sh
echo launch >>"$HOME/called"
case "$CASE" in
fail)
    echo 'recorder: Cannot capture display' >&2
    exit 1 ;;
esac
echo RECORDING
echo PAUSED
echo RESUMED
echo 'TIME 30 447'
echo 'recorder: start 320x200 fps=15 transport=shared' >&2
echo 'recorder: resize 320x200 to 320x200' >&2
echo 'recorder: start private-window-title' >&2
echo 'recorder: waiting private-path' >&2
echo 'recorder: finish frames=445 result=private-path' >&2
i=0
while test "$i" -lt 100; do
    echo "recorder: waiting frame=$i" >&2
    i=$((i+1))
done
echo 'recorder: finish frames=451 result=ok' >&2
SCRIPT
chmod 700 "$RUNNER"

# Подменяем только пути к вспомогательным программам. Захват экрана не вызывается.
port=$tmp
studio="$ROOT/pkgs/synapse-recorder-desktop"
cp "$studio/ink.h" "$tmp/"
sed 's|"/usr/libexec/recorder-grab"|"/bin/true"|;s|"/bin/recorder"|QString::fromUtf8(qgetenv("RUNNER"))|;s/^int main(int argc,char \*\*argv)/int studioMain(int argc,char **argv)/' "$studio/main.cpp" >"$tmp/main.cpp"
cat >>"$tmp/main.cpp" <<'CPP'
int main(int argc, char **argv) {
    QApplication app(argc,argv);
    Studio ui;
    ui.show();
    auto *record=ui.findChild<QPushButton *>("record");
    if (!record) { std::fputs("No record button\n",stderr); return 1; }
    QTimer::singleShot(30,record,[record](){ record->click(); record->click(); });
    QTimer::singleShot(400,record,&QPushButton::click);
    QTimer::singleShot(1800,&app,&QCoreApplication::quit);
    return app.exec();
}
CPP
payload=$tmp
sed -n '1,/^"\$CC"/{ /^"\$CC"/!p; }' "$studio/recipe.sh" >"$tmp/compile"
source "$tmp/compile"
for CASE in ok fail; do
    export CASE
    : >"$tmp/called"
    timeout 25 /lib/ld-musl-x86_64.so.1 --library-path "$runtime" "$tmp/usr/libexec/qt6/recorder-desktop" 2>"$tmp/log" || { cat "$tmp/log"; exit 1; }
    test "$(wc -l <"$tmp/called")" -eq 1
    grep -qx 'recorder: cancelled before launch' "$tmp/log"
    if [[ $CASE == ok ]]; then
        grep -qx 'recorder: start 320x200 fps=15 transport=shared' "$tmp/log"
        grep -qx 'recorder: pause' "$tmp/log"
        grep -qx 'recorder: resume' "$tmp/log"
        grep -qx 'recorder: resize 320x200 to 320x200' "$tmp/log"
        grep -qx 'recorder: finish elapsed=30 frames=451 result=ok exit=0 normal=1' "$tmp/log"
        ! grep -q 'private-' "$tmp/log" || exit 1
        test "$(grep -c '^recorder:' "$tmp/log")" -le 52
    else
        grep -qx 'recorder: finish elapsed=0 frames=0 result=capture exit=1 normal=1' "$tmp/log"
    fi
    echo "RECORDER_GUI_PASS $CASE"
done
