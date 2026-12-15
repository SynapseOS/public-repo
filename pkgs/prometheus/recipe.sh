# recipe.sh: Собрать Prometheus из исходников со встроенным интерфейсом
# Автор: Елчинян Арен Артурович, 2026, x86_64, Linux amd64 ABI
# Подсистема: мониторинг
# Первое изменение: 23.10.2026, последнее изменение: 15.12.2026
# Статус доступа: общедоступный

prepare

fetch 'https://github.com/prometheus/prometheus/releases/download/v3.17.0/prometheus-web-ui-3.17.0.tar.gz' \
    '7ccce00ce1179e1b9efb28c82b63b6bed11b6503be9a371cb364f6be9cb84d01' \
    "$work/web-ui.tar.gz"
tar -xzf "$work/web-ui.tar.gz" -C "$source/web/ui"
(
    cd "$source"
    scripts/compress_assets.sh
)

go="$BUILD_ROOT/go/go/bin/go"
export CGO_ENABLED=0 GOOS=linux GOARCH=amd64 GOAMD64=v1 GOTOOLCHAIN=local
export GOCACHE="$work/go-cache" GOMODCACHE="$work/modules" GOMAXPROCS="$JOBS"
(
    cd "$source"
    "$go" mod download
    "$go" mod verify
    "$go" build -p "$JOBS" -mod=readonly -trimpath -buildvcs=false -tags builtinassets \
        -ldflags='-s -w -X github.com/prometheus/common/version.Version=3.17.0' \
        -o "$work/prometheus" ./cmd/prometheus
)

copy "$work/prometheus" bin/prometheus
copy "$port/prometheus.yml" etc/prometheus/prometheus.yml
copy "$port/service" etc/services/prometheus
copy "$source/LICENSE" usr/share/licenses/prometheus/LICENSE
copy "$source/NOTICE" usr/share/licenses/prometheus/NOTICE
