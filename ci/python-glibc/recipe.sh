# CPython 3.13 x86_64 для glibc. Нужен изолированный сборщик Debian 13 amd64.
[[ $TARGET_ARCH == x86_64 && $(gcc -dumpmachine) == x86_64-linux-gnu ]]
[[ $(cut -d. -f1 /etc/debian_version) == 13 ]]
prepare
wheel="$source/$(jq -er .pip_bootstrap.archive_member "$spec")"
printf '%s  %s\n' "$(jq -er .pip_bootstrap.sha256 "$spec")" "$wheel" | sha256sum -c -
prefix=/usr/lib/python-glibc
dest="$payload$prefix"
interp=/lib64/ld-linux-x86-64.so.2
(
    cd "$source"
    unset MODULE_BUILDTYPE PYTHONHOME PYTHONPATH PKG_CONFIG_PATH LD_LIBRARY_PATH LIBRARY_PATH CPATH CONFIG_SITE
    export CC=gcc CXX=g++ PKG_CONFIG=pkg-config CFLAGS=-O2 CPPFLAGS='' LDFLAGS=''
    export LDFLAGS_NODIST="-Wl,--dynamic-linker,$interp -Wl,--disable-new-dtags,-rpath,$prefix/lib"
    ./configure --prefix="$prefix" --enable-shared --without-static-libpython \
        --with-system-expat --enable-loadable-sqlite-extensions --disable-test-modules \
        --with-ensurepip=no --with-openssl-rpath=no
    make -j"$JOBS"
    make -j1 altinstall DESTDIR="$payload" COMPILEALL_OPTS=-j1
)
stdlib="$dest/lib/python3.13"
exe="$dest/bin/python3.13"
test -s "$dest/include/python3.13/Python.h"
test -s "$dest/lib/libpython3.13.so.1.0"
test -s "$stdlib/venv/__init__.py"
cmp "$wheel" "$stdlib/ensurepip/_bundled/${wheel##*/}"
find "$dest" -name '*.pyc' -delete
# В spkg поддерживаются только обычные файлы. Ссылки не должны выходить из пакета.
while IFS= read -r -d '' link; do
    target=$(realpath -e "$link")
    [[ $target == "$dest/"* && -f $target ]]
    cp --remove-destination "$target" "$link"
done < <(find "$dest" -type l -print0)
for ext in _ssl _hashlib _sqlite3 _ctypes zlib _bz2 _lzma _socket _posixsubprocess select pyexpat readline; do
    test -s "$stdlib/lib-dynload/$ext.cpython-313-x86_64-linux-gnu.so"
done
test -s "$stdlib/_sysconfigdata__linux_x86_64-linux-gnu.py"
readelf -lW "$exe" | grep -F "Requesting program interpreter: $interp]"
readelf -dW "$exe" | grep -F 'Shared library: [libpython3.13.so.1.0]'
readelf -dW "$exe" | grep -F '(RPATH)' | grep -F "[$prefix/lib]"
# Не устанавливаем pip в базовую среду. Обычный venv использует закреплённый wheel.
printf '[externally-managed]\nError=Create a virtual environment with python3-glibc -m venv.\n' >"$stdlib/EXTERNALLY-MANAGED"
mkdir -p "$payload/bin"
python3 -IB "$port/pip-platform.py" "$dest"/lib/python3.13/ensurepip/_bundled/pip-*.whl "$(jq -er .pip_bootstrap.sha256 "$spec")"
# getpath ищет lib/python313.zip по всем предкам прежде, чем проверяет
# os.py. Локальный пустой ZIP закрепляет префикс даже рядом с musl Python.
python3 -IB -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1], "x").close()' "$dest/lib/python313.zip"
printf '#!/bin/bash\nexec %s/bin/python3.13 "$@"\n' "$prefix" >"$payload/bin/python3-glibc"
chmod 755 "$payload/bin/python3-glibc"
copy "$source/LICENSE" usr/share/licenses/python-glibc/LICENSE
runtime_deps "${prefix#/}/lib" /usr/lib/x86_64-linux-gnu
# Расширения Rust требуют libgcc_s, системная копия SynapseOS использует musl.
copy /usr/lib/x86_64-linux-gnu/libgcc_s.so.1 "${prefix#/}/lib/libgcc_s.so.1"
readelf -dW "$dest/lib/libgcc_s.so.1" | grep -F 'Shared library: [libc.so.6]'
# Фиксируем версии и происхождение частных зависимостей без копирования glibc.
for lib in "$dest"/lib/*.so*; do
    soname=${lib##*/}
    [[ $soname == libpython* ]] && continue
    host=$(realpath -e "/usr/lib/x86_64-linux-gnu/$soname")
    cmp "$host" "$lib"
    owner=$(dpkg-query -S "$host" | sed -n '1s/: .*//p')
    [[ -n $owner && ${owner%%:*} != libc6 ]]
    copy "/usr/share/doc/${owner%%:*}/copyright" "usr/share/licenses/python-glibc/${owner%%:*}/copyright"
    printf '%s %s %s %s\n' "$soname" "$owner" "$(dpkg-query -W -f='${Version}' "$owner")" "$(sha256sum "$lib" | cut -d' ' -f1)"
done >"$work/runtime.lock"
copy "$work/runtime.lock" usr/share/licenses/python-glibc/runtime.lock
