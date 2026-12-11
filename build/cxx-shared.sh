#!/bin/bash
# cxx-shared.sh: C++ для общих библиотек musl и Mesa
# Автор: Елчинян Арен Артурович, 2026
# Подсистема: графические пакеты
# Первое изменение: 18.10.2026, последнее изменение: 10.12.2026
# Статус доступа: общедоступный

set -euo pipefail

musl="$SDK/apps/musl"
headers="$BUILD_ROOT/mesa/cxx-headers/usr/include/c++/14.2.0"
flags=(-nostdinc -nostdinc++ -isystem "$headers" -isystem "$headers/x86_64-alpine-linux-musl"
	-isystem "$headers/backward" -isystem "$(gcc -print-file-name=include)"
	-isystem "$musl/obj/include" -isystem "$musl/include" -isystem "$musl/arch/x86_64"
	-isystem "$musl/arch/generic" -fno-stack-protector -fPIC -mno-red-zone)
mode=${SYNAPSE_LINK_MODE:-dynamic}
link=1
qt_link=0

for arg; do
	case "$arg" in
		-c | -E | -S | -M | -MM | --version | -dump*)
			link=0
			;;
		-shared)
			mode=shared
			;;
		-lQt6*)
			qt_link=1
			;;
	esac
done

if [[ $link == 0 ]]; then
	exec g++ "${flags[@]}" "$@"
fi

qt_deps=()
if [[ $qt_link == 1 ]]; then
	qt_deps+=("$BUILD_ROOT/qt6-base/stage/usr/lib/libdouble-conversion.so.3")
fi

linkflags=(-shared)

if [[ $mode != shared ]]; then
	linkflags=(-pie -Wl,--dynamic-linker=/lib/ld-musl-x86_64.so.1 "$musl/lib/Scrt1.o")
fi

exec g++ "${flags[@]}" -nostdlib "${linkflags[@]}" "$musl/lib/crti.o" \
	"$(gcc -print-file-name=crtbeginS.o)" "$@" "${qt_deps[@]}" -L"$musl/lib" \
	-L"$BUILD_ROOT/openjdk/payload/usr/lib/jvm/java-21-openjdk/lib" -l:libstdc++.so.6 -lc -l:libgcc_s.so.1 \
	"$(gcc -print-file-name=crtendS.o)" "$musl/lib/crtn.o"
