#!/bin/bash
# Сборка для проверки. Не используем общий каталог out или рабочий SDK.
set -euo pipefail
port=$(cd "$(dirname "$0")" && pwd)
export ROOT=$(realpath "$port/../..")
export SDK="$ROOT/sdk" TARGET_ARCH=x86_64 SYNAPSE_LINK_MODE=dynamic
name=python-glibc
stage_dir=$(mktemp -d)
trap 'rm -rf -- "$stage_dir"' EXIT
# Необязательная локальная распаковка официального amd64 .deb, только вне CI.
# В CI весь список по-прежнему должен быть установлен через apt.
local_tools=false
if [[ -n ${PYTHON_GLIBC_BSDTAR_DEB:-} ]]; then
    [[ -z ${CI:-} ]]
    tools="$stage_dir/tools"
    cp -- "$PYTHON_GLIBC_BSDTAR_DEB" "$stage_dir/tools.deb"
    echo "2b5a2e176e77aa2939d9144d3422f5e291f713ec62281a6c9699cd49fdd80e3e  $stage_dir/tools.deb" | sha256sum -c -
    [[ $(dpkg-deb -f "$stage_dir/tools.deb" Package) == libarchive-tools ]]
    [[ $(dpkg-deb -f "$stage_dir/tools.deb" Architecture) == amd64 ]]
    dpkg-checkbuilddeps -d "$(dpkg-deb -f "$stage_dir/tools.deb" Depends)" /dev/null
    dpkg-deb -x "$stage_dir/tools.deb" "$tools"
    export PATH="$tools/usr/bin:$PATH"
    [[ $(command -v bsdtar) == "$tools/usr/bin/bsdtar" ]]
    bsdtar --version
    local_tools=true
fi
missing=()
while IFS= read -r pkg; do
    if [[ $pkg == libarchive-tools && $local_tools == true ]]; then continue; fi
    [[ $(dpkg-query -W -f='${db:Status-Status}' "$pkg" 2>/dev/null || true) == installed ]] || missing+=("$pkg")
done < "$port/build-deps.txt"
if (( ${#missing[@]} )); then
    printf 'Missing build dependency: %s\n' "${missing[@]}" >&2
    exit 1
fi

export BUILD_ROOT="$stage_dir/work" OUT="$stage_dir/out" JOBS="${JOBS:-2}"
work="$BUILD_ROOT/$name"
payload="$work/payload"
spec="$ROOT/pkgs/python/port.json"
mkdir -p "$payload" "$OUT"
source "$ROOT/build/common.sh"
if [[ -f $ROOT/pkgs/.work/python/source.tar ]]; then
    cp --reflink=auto "$ROOT/pkgs/.work/python/source.tar" "$work/source.tar"
fi
source "$port/recipe.sh"
pack
gcc -shared -fPIC -I"$payload/usr/lib/python-glibc/include/python3.13" \
    "$port/probe.c" -o "$stage_dir/_synprobe.cpython-313-x86_64-linux-gnu.so"
python3 -IB "$port/verify.py" "$stage_dir"
