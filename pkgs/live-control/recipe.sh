# SynapseOS, сборка настольной панели диагностики Live, 17.12.2026
qt="$BUILD_ROOT/qt6-base/stage"
lab="$BUILD_ROOT/labwc"
runtime="$BUILD_ROOT/qt6-base/payload/usr/lib/qt6/runtime:$BUILD_ROOT/qt6-llvm-runtime/payload/usr/lib/qt6/llvm"
runtime+=":$qt/usr/lib:$BUILD_ROOT/weston/payload/usr/lib/weston/runtime"
cxx=(bash "$ROOT/build/cxx-shared.sh")
grab_cc=("$CC")
wayland_sdk="$lab/sdk"
launcher_flags=()
if [[ $TARGET_ARCH == aarch64 ]]; then
    qt=${ARM64_DESKTOP_SYSROOT:-$qt}
    crt=$(find "$qt/usr/lib/gcc/aarch64-alpine-linux-musl" -name crtbeginS.o -print -quit)
    test -f "$crt"
    flags=(--target=aarch64-alpine-linux-musl "--sysroot=$qt" "--gcc-install-dir=$(dirname "$crt")" -fuse-ld=lld -fPIC -pie)
    cxx=("${ARM64_CXX:-clang++}" "${flags[@]}")
    grab_cc=("${ARM64_CC:-clang}" "${flags[@]}")
    runtime="$qt/usr/lib:$qt/lib"
    wayland_sdk="$qt"
    launcher_flags+=('-DQT_APP_LIBRARY_PATH="/usr/lib/synapse-files:"')
fi
mkdir -p "$payload/usr/libexec/qt6" "$payload/bin" "$payload/usr/share/applications"
SYNAPSE_LINK_MODE=dynamic "${cxx[@]}" -std=c++20 -O2 -Wall -Wextra -Werror \
    -I"$BUILD_ROOT/mesa/payload/usr/include" -I"$qt/usr/include/qt6" -I"$qt/usr/include/qt6/QtWidgets" -I"$qt/usr/include/qt6/QtGui" \
    -I"$qt/usr/include/qt6/QtCore" "$port/main.cpp" -L"$qt/usr/lib" -Wl,-rpath-link,"$runtime" \
    -lQt6Widgets -lQt6Gui -lQt6Core -lQt6DBus -o "$payload/usr/libexec/qt6/live-control"
"$CC" "${launcher_flags[@]}" -O2 -Wall -Wextra -Werror '-DAPPLICATION_PATH="/usr/libexec/qt6/live-control"' \
    "$ROOT/pkgs/qt6-base/launch.c" -o "$payload/bin/live-control"
copy "$port/live-control.desktop" usr/share/applications/live-control.desktop
