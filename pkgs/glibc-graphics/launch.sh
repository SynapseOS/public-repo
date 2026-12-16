#!/bin/bash
# launch.sh: запуск приложения с отдельными графическими библиотеками glibc
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: Linux x86_64
# Подсистема: запуск приложений glibc
# Первое изменение: 02.12.2026, последнее изменение: 16.12.2026
# Статус доступа: общедоступный

# Пример запуска из каталога игры: glibc-graphics /opt/rimworld/RimWorldLinux
# Библиотеки musl и диагностические копии libc не входят в путь поиска
# Для отдельной проверки Intel Iris используется --require-iris
# Этот пакет упаковывает бинарные библиотеки Debian, а не собирает их исходники
runtime=/usr/lib/glibc-graphics
require_iris=0
prefer_opengl=0

if [ "${1:-}" = --prefer-opengl ]; then
	prefer_opengl=1
	shift
fi

if [ "$prefer_opengl" -eq 0 ] && [ "${1:-}" = --require-iris ]; then
	require_iris=1
	shift
fi

if [ "$#" -eq 0 ]; then
	echo 'Usage: glibc-graphics [--require-iris | --prefer-opengl] /absolute/path/to/program [arguments...]' >&2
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

# Дождаться ответа Xwayland в пределах общего срока проверки GLX
run_glx_probe() {
	local output child timer done_pid rc attempt=0 remaining deadline=$((SECONDS + 15))
	probe=
	output=$(mktemp /tmp/glx-probe.XXXXXXXX) || return 1
	while (( (remaining = deadline - SECONDS) > 0 )); do
		attempt=$((attempt + 1))
		/bin/glibc-glxinfo -B >"$output" 2>&1 &
		child=$!
		sleep "$remaining" &
		timer=$!
		if wait -n -p done_pid "$child" "$timer" 2>/dev/null; then
			rc=0
		else
			rc=$?
		fi
		if [[ ${done_pid:-} != "$child" ]]; then
			kill -KILL "$child" 2>/dev/null || :
			kill "$timer" 2>/dev/null || :
			rc=124
			break
		fi
		kill "$timer" 2>/dev/null || :
		wait "$timer" 2>/dev/null || :
		probe=$(<"$output")
		if (( rc == 0 )) || [[ $probe != *'unable to open display'* ]]; then
			rm -f "$output"
			return "$rc"
		fi
		printf 'Waiting for Xwayland display=%s attempt=%s\n' "${DISPLAY:-unset}" "$attempt" >&2
		sleep 1 || break
	done
	rm -f "$output"
	printf 'GLX readiness timeout after 15s (attempts=%s)\n' "$attempt" >&2
	return 124
}

if [ "$require_iris" -eq 1 ]; then
	run_glx_probe || {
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
	# Сборщику уже доступен результат той же строгой проверки
	if [[ $# == 2 && $1 == /bin/glibc-glxinfo && $2 == -B ]]; then
		printf '%s\n' "$probe"
		exit 0
	fi
fi

# Проверить доступный OpenGL 3.2 на том же дисплее и с тем же загрузчиком
probe_opengl() {
	run_glx_probe || return 1
	renderer=$(printf '%s\n' "$probe" | sed -n 's/^OpenGL renderer string: //p')
	context=$(printf '%s\n' "$probe" | sed -n 's/^OpenGL core profile version string: //p')
	[ -n "$renderer" ] && printf '%s\n' "$context" | awk -F '[. ]+' '
		NR == 1 { ok = ($1 ~ /^[0-9]+$/ && $2 ~ /^[0-9]+$/ && ($1 > 3 || ($1 == 3 && $2 >= 2))) }
		END { exit !ok }
	'
}

if [ "$prefer_opengl" -eq 1 ]; then
	# Сначала обычный выбор Mesa. Только при отказе пробуем принудительный software
	if ! probe_opengl; then
		printf '%s\n' 'Default OpenGL context unavailable, trying software' >&2
		export LIBGL_ALWAYS_SOFTWARE=1
		unset MESA_LOADER_DRIVER_OVERRIDE
		if ! probe_opengl; then
			printf '%s\n' "$probe" 'No usable OpenGL 3.2 core profile' >&2
			exit 1
		fi
	fi

	case "$renderer" in
		*llvmpipe*|*softpipe*|*lavapipe*|*SwiftShader*|*swrast*) backend=software ;;
		*)
			backend=unknown
			if printf '%s\n' "$probe" | grep -q 'Accelerated: yes'; then
				backend=hardware
			elif printf '%s\n' "$probe" | grep -q 'Accelerated: no'; then
				backend=software
			fi
			;;
	esac
	printf 'OpenGL backend=%s renderer=%s core=%s\n' "$backend" "$renderer" "$context" >&2
fi

exec "$@"
