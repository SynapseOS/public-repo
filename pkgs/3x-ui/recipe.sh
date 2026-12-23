# recipe.sh: Собрать пакет панели 3x-ui и Xray-core
# Автор: Елчинян Арен Артурович, 2026
# Подсистема: серверные пакеты, первое изменение: 14.11.2026, последнее изменение: 23.12.2026
# Статус доступа: общедоступный

fetch "$(jq -er .source "$spec")" "$(jq -er .sha256 "$spec")" "$work/x-ui-v3.12.0.tar.gz"
fetch "$(jq -er .panel_source "$spec")" "$(jq -er .panel_sha256 "$spec")" \
    "$work/panel-v3.12.0.tar.gz"
fetch "$(jq -er .xray_source "$spec")" "$(jq -er .xray_sha256 "$spec")" \
    "$work/xray-v26.11.9.tar.gz"

tar -xzf "$work/x-ui-v3.12.0.tar.gz" -C "$work" \
    x-ui/bin/geoip.dat x-ui/bin/geosite.dat
tar -xzf "$work/panel-v3.12.0.tar.gz" -C "$work"
tar -xzf "$work/xray-v26.11.9.tar.gz" -C "$work"

panel_source="$work/3x-ui-3.12.0"
xray_source="$work/Xray-core-26.11.9"
# Сборка фронтенда требует Node 26: gen:api импортирует .ts напрямую,
# а vite.config.js использует node:sqlite
node_version=26.15.0
node_arch=x64
if [[ $(uname -m) == aarch64 ]]; then
    node_arch=arm64
fi
node_sum=8cca2e7a67e8e7d21ba7929638b18c5ad1c77a3229c1105b687dd1522b7c3fc6
if [[ $node_arch == arm64 ]]; then
    node_sum=9e5b85bcf94d014fa1790a3215f9d72974ad5832fa9f9b9459fa01d415fd30af
fi
fetch "https://nodejs.org/dist/v$node_version/node-v$node_version-linux-$node_arch.tar.xz" \
    "$node_sum" "$work/node.tar.xz"

if [[ ! -x $work/node/bin/node ]] || \
   [[ $("$work/node/bin/node" --version) != "v$node_version" ]]; then
    mkdir -p "$work/node-new"
    bsdtar -xf "$work/node.tar.xz" -C "$work/node-new" --strip-components=1
    rm -rf -- "$work/node"
    mv "$work/node-new" "$work/node"
fi

frontend_root=$(mktemp -d "$TMPDIR/3x-ui-ui.XXXXXXXX")
trap 'rm -rf -- "$frontend_root"' EXIT
cp -a "$panel_source/." "$frontend_root/"
(
    cd "$frontend_root/frontend"
    export PATH="$work/node/bin:$PATH"
    npm ci --cache "$BUILD_ROOT/npm-cache" --no-audit --no-fund
    X_UI_VERSION=$(jq -er .upstream_version "$spec") npm run build
)
cp -a "$frontend_root/internal/web/dist" "$panel_source/internal/web/dist"

platform=amd64
if [[ $TARGET_ARCH == aarch64 ]]; then
    platform=arm64
fi

go="$BUILD_ROOT/go/go/bin/go"
export GOOS=linux GOARCH=$platform GOAMD64=v1 GOTOOLCHAIN=local GOTELEMETRY=off
export GOMODCACHE="$work/modules" GOCACHE="$work/go-cache" GOMAXPROCS="$JOBS"
(
    cd "$panel_source"
    "$go" mod download
    "$go" mod verify
    CGO_ENABLED=1 CC="$SDK/apps/apps/common/musl-cc" "$go" build -p "$JOBS" \
        -mod=readonly -trimpath -buildvcs=false \
        -ldflags="-s -w -linkmode external -extldflags '-static -Wl,--build-id=none'" \
        -o "$work/x-ui/x-ui" .
)
(
    cd "$xray_source"
    "$go" mod download
    "$go" mod verify
    CGO_ENABLED=0 "$go" build -p "$JOBS" -mod=readonly -trimpath -buildvcs=false \
        -ldflags='-s -w' -o "$work/x-ui/bin/xray-linux-$platform" ./main
)

install -Dm755 "$port/launcher" "$payload/bin/3x-ui"
install -Dm755 "$work/x-ui/x-ui" "$payload/usr/libexec/3x-ui/x-ui"
install -Dm755 "$work/x-ui/bin/xray-linux-$platform" "$payload/usr/libexec/3x-ui/xray-linux-$platform"
copy "$work/x-ui/bin/geoip.dat" usr/libexec/3x-ui/geoip.dat
copy "$work/x-ui/bin/geosite.dat" usr/libexec/3x-ui/geosite.dat
copy "$panel_source/LICENSE" usr/share/licenses/3x-ui/LICENSE
copy "$xray_source/LICENSE" usr/share/licenses/3x-ui/Xray-LICENSE
copy "$port/service" etc/services/3x-ui
copy "$port/README.md" usr/share/help/3x-ui.md
