#!/bin/bash
# check.sh: проверка изоляции и зависимостей графического набора glibc
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: Linux x86_64
# Подсистема: проверки пакетов
# Первое изменение: 02.12.2026, последнее изменение: 11.12.2026
# Статус доступа: общедоступный

set -euo pipefail
tree=$(realpath "${1:?Payload directory required}")
runtime="$tree/usr/lib/glibc-graphics"
count=0

[[ -x $tree/bin/glibc-graphics ]]
[[ -x $tree/bin/glibc-glxinfo ]]
bash -n "$tree/bin/glibc-graphics"

for library in libGL.so.1 libGLX.so.0 libGLX_mesa.so.0 libLLVM.so.19.1 \
	dri/swrast_dri.so dri/virtio_gpu_dri.so dri/iris_dri.so dri-iris/iris_dri.so \
	dri/radeonsi_dri.so dri/nouveau_dri.so; do
	[[ -f $runtime/$library ]]
done

readelf -Ws "$runtime/dri-iris/iris_dri.so" |
	grep '__driDriverGetExtensions_iris' >/dev/null

while IFS= read -r -d '' file; do
	case "${file#"$tree/"}" in
		bin/glibc-graphics | usr/share/*) continue ;;
		bin/glibc-glxinfo) ;;
		usr/lib/glibc-graphics/*) ;;
		*) echo "Unexpected package path: $file" >&2; exit 1 ;;
	esac

	case "${file##*/}" in
		libc.so* | ld-linux* | libc.musl* | libpthread.so* | libm.so* | libdl.so* | librt.so*)
			echo "C runtime must come from the glibc package: $file" >&2
			exit 1
			;;
	esac

	LC_ALL=C readelf -hW "$file" | grep -Eq 'Machine:[[:space:]]+Advanced Micro Devices X86-64$'
	while IFS= read -r library; do
		case "$library" in
			libc.so.6 | libm.so.6 | libmvec.so.1 | libpthread.so.0 | libdl.so.2 | librt.so.1 | \
				libresolv.so.2 | libutil.so.1 | ld-linux-x86-64.so.2)
				continue
				;;
		esac

		if [[ ! -f $runtime/$library ]]; then
			echo "Missing glibc graphics dependency $library, required by $file" >&2
			exit 1
		fi
	done < <(readelf -dW "$file" | sed -n 's/.*(NEEDED).*\[\(.*\)\].*/\1/p')
	count=$((count + 1))
done < <(find "$tree" -type f -print0)

if find "$tree" -type l -print -quit | grep -q .; then
	echo 'Unexpected symlink in the package payload' >&2
	exit 1
fi

printf 'GLIBC_GRAPHICS_PAYLOAD_PASS %s\n' "$count"
