#!/bin/bash
# Запуск обычным пользователем в госте. При наличии передать каталог проверенных колёс.
set -euo pipefail
if [ "$#" -gt 0 ]; then
    wheels=$(cd "$1" && pwd -P)
fi
cd "$(dirname "$0")"
test "$(id -u)" != 0
unset PYTHONHOME PYTHONPATH LD_LIBRARY_PATH LD_PRELOAD
export PIP_CONFIG_FILE=/dev/null PIP_NO_INDEX=1 PIP_DISABLE_PIP_VERSION_CHECK=1
base=/usr/lib/python-glibc/bin/python3.13
readelf -lW "$base" | grep -F 'Requesting program interpreter: /lib64/ld-linux-x86-64.so.2]'
readelf -dW "$base" | grep -F 'Shared library: [libpython3.13.so.1.0]'
tmp=$(mktemp -d /tmp/python-glibc.XXXXXXXX)
trap 'rm -rf -- "$tmp"' EXIT
/bin/python3-glibc -IB smoke.py base
/bin/python3-glibc -IB -m venv --copies "$tmp/venv"
py="$tmp/venv/bin/python"
"$py" -IB -m pip --version
"$py" -IB smoke.py venv
if [ "$#" -eq 0 ]; then
    echo 'BLOCKED Pillow and cryptography wheels not provided'
    exit 2
fi
"$py" -IB -m pip install --no-index --no-cache-dir --only-binary=:all: --find-links "$wheels" Pillow cryptography
"$py" -IB -m pip check
"$py" -IB smoke.py wheels
shopt -s nullglob
cpu_wheels=("$wheels"/torch-*+cpu*cp313*x86_64.whl)
if (( ${#cpu_wheels[@]} )); then
    "$py" -IB -m pip install --no-index --no-cache-dir --only-binary=:all: --find-links "$wheels" torch
    "$py" -IB smoke.py torch
else
    echo 'SKIP no CPU torch cp313 wheel'
fi
