# recipe.sh: собрать тест узоров для Wayland
# Автор: Елчинян Арен Артурович, 2026, архитектура x86_64, ABI musl

# Описание файла: собирает окно Qt и лаунчер для SynapseOS
# Подсистема: графические тесты
# Первое изменение: 02.12.2026
# Последнее изменение: 02.12.2026
# Доступ: общедоступный

if [[ $TARGET_ARCH != x86_64 ]]; then
    echo "Тест узоров пока доступен только для x86_64" >&2
    exit 1
fi

qt="$BUILD_ROOT/qt6-base/stage"
runtime="$BUILD_ROOT/qt6-base/payload/usr/lib/qt6/runtime"
runtime+=":$BUILD_ROOT/qt6-llvm-runtime/payload/usr/lib/qt6/llvm:$qt/usr/lib"
runtime+=":$BUILD_ROOT/weston/payload/usr/lib/weston/runtime"

mkdir -p "$payload/usr/libexec/qt6" "$payload/bin" "$payload/usr/share/applications"

bash "$ROOT/build/cxx-shared.sh" -std=c++20 -O2 -Wall -Wextra -Werror -D__synapse__ \
    -I"$qt/usr/include/qt6" -I"$qt/usr/include/qt6/QtWidgets" \
    -I"$qt/usr/include/qt6/QtGui" -I"$qt/usr/include/qt6/QtCore" \
    "$port/main.cpp" -L"$qt/usr/lib" -Wl,-rpath-link,"$runtime" \
    -Wl,--no-allow-shlib-undefined -lQt6Widgets -lQt6Gui -lQt6DBus -lQt6Core \
    -o "$payload/usr/libexec/qt6/wayland-pattern-test"

"$CC" -O2 -Wall -Wextra -Werror -Wl,--build-id=none \
    '-DAPPLICATION_PATH="/usr/libexec/qt6/wayland-pattern-test"' \
    "$ROOT/pkgs/qt6-base/launch.c" -o "$payload/bin/wayland-pattern-test"

cp "$port/wayland-pattern-test.desktop" "$payload/usr/share/applications/"
