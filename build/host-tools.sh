#!/bin/bash
# host-tools.sh: локальные закреплённые инструменты сборки
# Автор: Елчинян Арен Артурович, 2026
# Подсистема: сборка пакетов
# Первое изменение: 18.10.2026, последнее изменение: 03.12.2026
# Статус доступа: общедоступный

set -euo pipefail
source "$ROOT/build/common.sh"

command -v dpkg-deb >/dev/null
mkdir -p "$BUILD_ROOT/host-tools"
exec 9>"$BUILD_ROOT/host-tools/build.lock"
flock 9

while IFS=$'\t' read -r name filename url sha; do
	if [[ -x $BUILD_ROOT/host-tools/root/usr/bin/$name ]]; then
		continue
	fi

	fetch "$url" "$sha" "$BUILD_ROOT/host-tools/$filename"
	dpkg-deb -x "$BUILD_ROOT/host-tools/$filename" "$BUILD_ROOT/host-tools/root"
done < <(jq -r '.[] | [.name,.file,.source,.sha256] | @tsv' "$ROOT/pkgs/libpcap/host-tools.json")
