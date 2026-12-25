# recipe.sh: упаковка Node.js 26 LTS для musl
# Copyright (c) 2021-2026 Елчинян Арен Артурович
# Архитектура: x86_64, ABI Linux и musl
# Подсистема: серверные пакеты
# Статус доступа: общедоступный
fetch "$(jq -er .source "$spec")" "$(jq -er .sha256 "$spec")" "$work/source.tar"
source_directory=$(jq -er .source_directory "$spec")
tar -xJf "$work/source.tar" -C "$work" "$source_directory/bin/node" "$source_directory/LICENSE" \
    "$source_directory/lib/node_modules/npm"
source="$work/$source_directory"
runtime=https://dl-cdn.alpinelinux.org/alpine/v3.24/main/x86_64
fetch "$runtime/libgcc-15.2.0-r5.apk" \
    393dcd32629f06d7d85409c272d142d0c082772d10b87ef55ee82f47de3be637 "$work/libgcc.apk"
fetch "$runtime/libstdc++-15.2.0-r5.apk" \
    14c987b556f5385a5db18376e788c75f37d85321b8dc1920d926ea7daac1d6f6 "$work/libstdcxx.apk"
fetch "$runtime/libatomic-15.2.0-r5.apk" \
    c5ec550c73dd7b4e81e206fdff3cf4c46b0ae1b29fec1db5cd4e12d88416abbf "$work/libatomic.apk"

mkdir -p "$work/gcc-runtime"
tar --warning=no-unknown-keyword -xzf "$work/libgcc.apk" \
    -C "$work/gcc-runtime" usr/lib/libgcc_s.so.1
tar --warning=no-unknown-keyword -xzf "$work/libstdcxx.apk" \
    -C "$work/gcc-runtime" usr/lib/libstdc++.so.6.0.34
tar --warning=no-unknown-keyword -xzf "$work/libatomic.apk" \
    -C "$work/gcc-runtime" usr/lib/libatomic.so.1.2.0

copy "$work/gcc-runtime/usr/lib/libgcc_s.so.1" usr/lib/nodejs26/libgcc_s.so.1
copy "$work/gcc-runtime/usr/lib/libstdc++.so.6.0.34" usr/lib/nodejs26/libstdc++.so.6
copy "$work/gcc-runtime/usr/lib/libatomic.so.1.2.0" usr/lib/nodejs26/libatomic.so.1
copy "$source/bin/node" bin/node26
copy "$source/LICENSE" usr/share/licenses/nodejs26/LICENSE
mkdir -p "$payload/usr/lib/nodejs26/node_modules"
cp -a "$source/lib/node_modules/npm" "$payload/usr/lib/nodejs26/node_modules/npm"
cat > "$payload/bin/npm26" <<'EOF'
#!/bin/sh
exec /bin/node26 /usr/lib/nodejs26/node_modules/npm/bin/npm-cli.js "$@"
EOF
cat > "$payload/bin/npx26" <<'EOF'
#!/bin/sh
exec /bin/node26 /usr/lib/nodejs26/node_modules/npm/bin/npx-cli.js "$@"
EOF
chmod 755 "$payload/bin/npm26" "$payload/bin/npx26"
strip --strip-debug "$payload/bin/node26"
patchelf --force-rpath --set-rpath /usr/lib/nodejs26 "$payload/bin/node26"
