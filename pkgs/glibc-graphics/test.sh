#!/bin/bash
# test.sh: отрицательные проверки изоляции графических библиотек glibc
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: Linux x86_64
# Подсистема: проверки пакетов
# Первое изменение: 02.12.2026, последнее изменение: 16.12.2026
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

# Изолировать проверку таймера от библиотек и дисплея хоста.
sed -n '/^run_glx_probe() {$/,/^}$/p' "$tree/bin/glibc-graphics" |
	sed 's|/bin/glibc-glxinfo|"$test_dir/glxinfo"|;s|mktemp /tmp/|mktemp "$test_dir"/|' > "$test_dir/probe.sh"
cat > "$test_dir/glxinfo" <<'PROBE'
#!/bin/bash
case "$PROBE_MODE" in
	slow) exec sleep 120 ;;
	blocked)
		if [[ ! -e $test_dir/blocked ]]; then
			touch "$test_dir/blocked"
			echo stale-renderer
			exec sleep 120
		fi
		echo renderer-after-reconnect ;;
	error) exit 7 ;;
	ready)
		if [[ ! -e $test_dir/seen ]]; then
			touch "$test_dir/seen"
			echo "unable to open display" >&2
			exit 1
		fi
		echo renderer-ready ;;
	ok) echo renderer-ok ;;
esac
PROBE
chmod 755 "$test_dir/glxinfo"
source "$test_dir/probe.sh"
export test_dir PROBE_MODE=error
rc=0
run_glx_probe || rc=$?
[[ $rc == 7 ]]
PROBE_MODE=ready
run_glx_probe 2>"$test_dir/retry.log"
[[ $probe == renderer-ready ]]
grep -q 'attempt=1' "$test_dir/retry.log"
PROBE_MODE=blocked
run_glx_probe 2>"$test_dir/reconnect.log"
[[ $probe == renderer-after-reconnect ]]
grep -q 'GLX probe incomplete attempt=1' "$test_dir/reconnect.log"
PROBE_MODE=slow
started=$SECONDS
run_glx_probe 2>"$test_dir/timeout.log" || rc=$?
[[ $rc == 124 && $((SECONDS - started)) -le 16 ]]
grep -q 'GLX probe incomplete attempt=2' "$test_dir/timeout.log"
grep -q 'GLX readiness timeout after 15s' "$test_dir/timeout.log"
PROBE_MODE=ok
run_glx_probe
[[ $probe == renderer-ok ]]
printf 'GLIBC_GRAPHICS_PROBE_PASS\n'
