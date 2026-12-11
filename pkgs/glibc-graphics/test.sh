#!/bin/bash
# test.sh: отрицательные проверки изоляции графических библиотек glibc
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: Linux x86_64
# Подсистема: проверки пакетов
# Первое изменение: 02.12.2026, последнее изменение: 11.12.2026
# Статус доступа: общедоступный

set -euo pipefail
port=$(cd "$(dirname "$0")" && pwd)
tree=$(realpath "${1:?Payload directory required}")
: "${TMPDIR:?Set TMPDIR to the test artifact disk}"
test_dir=$(mktemp -d "$TMPDIR/glibc-graphics-test.XXXXXXXX")

# Удалить только созданное этим тестом дерево с жёсткими ссылками
cleanup() {
	rm -rf -- "$test_dir"
}

# Убедиться, что проверка отвергает повреждённый состав пакета
reject() {
	if bash "$port/check.sh" "$test_dir/root" >"$test_dir/rejection.log" 2>&1; then
		echo 'Expected payload rejection did not happen' >&2
		exit 1
	fi
}

trap cleanup EXIT
mkdir "$test_dir/root"
cp -al "$tree/." "$test_dir/root/"
runtime="$test_dir/root/usr/lib/glibc-graphics"
mv "$runtime/dri-iris/iris_dri.so" "$test_dir/removed-driver"
reject
mv "$test_dir/removed-driver" "$runtime/dri-iris/iris_dri.so"
rm "$test_dir/rejection.log"
mv "$runtime/libgbm.so.1" "$test_dir/removed-library"
reject
grep -q 'Missing glibc graphics dependency libgbm.so.1' "$test_dir/rejection.log"
mv "$test_dir/removed-library" "$runtime/libgbm.so.1"
rm "$test_dir/rejection.log"
mv "$runtime/dri/iris_dri.so" "$test_dir/removed-driver"
reject
mv "$test_dir/removed-driver" "$runtime/dri/iris_dri.so"
rm "$test_dir/rejection.log"
ln "$runtime/libGL.so.1" "$runtime/libc.so.6"
reject
grep -q 'C runtime must come from the glibc package' "$test_dir/rejection.log"
rm "$runtime/libc.so.6" "$test_dir/rejection.log"
bash "$port/check.sh" "$test_dir/root"
printf 'GLIBC_GRAPHICS_REJECTION_PASS\n'
