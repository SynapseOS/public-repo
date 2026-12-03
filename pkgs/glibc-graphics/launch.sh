#!/bin/bash
# launch.sh: запуск приложения с отдельными графическими библиотеками glibc
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: Linux x86_64
# Подсистема: запуск приложений glibc
# Первое изменение: 02.12.2026, последнее изменение: 02.12.2026
# Статус доступа: общедоступный

# Пример запуска из каталога игры: glibc-graphics /opt/rimworld/RimWorldLinux
# Библиотеки musl и диагностические копии libc не входят в путь поиска
# Выбор программного драйвера остаётся явным через LIBGL_ALWAYS_SOFTWARE
# Этот пакет упаковывает бинарные библиотеки Debian, а не собирает их исходники
runtime=/usr/lib/glibc-graphics

if [ "$#" -eq 0 ]; then
	echo 'Usage: glibc-graphics /absolute/path/to/program [arguments...]' >&2
	exit 2
fi

case "$1" in
	/*) ;;
	*)
		echo 'An absolute executable path is required' >&2
		exit 2
		;;
esac

if [ ! -x "$1" ] || [ ! -f /lib/ld-linux-x86-64.so.2 ] || [ ! -f "$runtime/libGL.so.1" ]; then
	echo 'Missing application, glibc loader or graphics runtime' >&2
	exit 1
fi

unset LD_PRELOAD LD_AUDIT
export LD_LIBRARY_PATH="$runtime:/lib"
export LIBGL_DRIVERS_PATH="$runtime/dri"
export __GLX_VENDOR_LIBRARY_NAME=mesa
exec "$@"
