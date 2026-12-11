#!/bin/bash
# launch.sh: запуск приложения с отдельными графическими библиотеками glibc
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: Linux x86_64
# Подсистема: запуск приложений glibc
# Первое изменение: 02.12.2026, последнее изменение: 11.12.2026
# Статус доступа: общедоступный

# Пример запуска из каталога игры: glibc-graphics /opt/rimworld/RimWorldLinux
# Библиотеки musl и диагностические копии libc не входят в путь поиска
# Для Intel Iris нужен --require-iris и работающий render node
# Этот пакет упаковывает бинарные библиотеки Debian, а не собирает их исходники
runtime=/usr/lib/glibc-graphics
require_iris=0

if [ "${1:-}" = --require-iris ]; then
	require_iris=1
	shift
fi

if [ "$#" -eq 0 ]; then
	echo 'Usage: glibc-graphics [--require-iris] /absolute/path/to/program [arguments...]' >&2
	exit 2
fi

case "$1" in
	/*) ;;
	*)
		echo 'An absolute executable path is required' >&2
		exit 2
		;;
esac

if [ "$require_iris" -eq 1 ]; then
	if [ ! -c /dev/dri/renderD128 ] || [ ! -r /dev/dri/renderD128 ] ||
	   [ ! -w /dev/dri/renderD128 ] || [ ! -f "$runtime/dri-iris/iris_dri.so" ] ||
	   [ ! -x /bin/glibc-glxinfo ]; then
		echo 'Intel Iris render node or driver is unavailable' >&2
		exit 1
	fi
	unset LIBGL_ALWAYS_SOFTWARE LIBGL_ALWAYS_INDIRECT
	export MESA_LOADER_DRIVER_OVERRIDE=iris
	export LIBGL_DRIVERS_PATH="$runtime/dri-iris"
fi

if [ ! -x "$1" ] || [ ! -f /lib/ld-linux-x86-64.so.2 ] || [ ! -f "$runtime/libGL.so.1" ]; then
	echo 'Missing application, glibc loader or graphics runtime' >&2
	exit 1
fi

unset LD_PRELOAD LD_AUDIT
export LD_LIBRARY_PATH="$runtime:/lib"
if [ "$require_iris" -eq 0 ]; then
	export LIBGL_DRIVERS_PATH="$runtime/dri"
fi
export __GLX_VENDOR_LIBRARY_NAME=mesa

if [ "$require_iris" -eq 1 ]; then
	probe=$(/bin/glibc-glxinfo -B 2>&1) || {
		printf '%s\n' "$probe" >&2
		echo 'Intel Iris GLX probe failed' >&2
		exit 1
	}
	renderer=$(printf '%s\n' "$probe" | sed -n 's/^OpenGL renderer string: //p')
	case "$renderer" in
		*Intel*Iris*) ;;
		*)
			printf 'Hardware GLX renderer unavailable: %s\n' "$renderer" >&2
			exit 1
			;;
	esac
	if ! printf '%s\n' "$probe" | grep -q 'Accelerated: yes'; then
		echo 'Intel Iris GLX is not accelerated' >&2
		exit 1
	fi
fi

exec "$@"
