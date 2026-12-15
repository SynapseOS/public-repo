# recipe.sh: Собрать Alertmanager из исходников
# Автор: Елчинян Арен Артурович, 2026, x86_64, Linux amd64 ABI
# Подсистема: мониторинг
# Первое изменение: 23.10.2026, последнее изменение: 15.12.2026
# Статус доступа: общедоступный

prepare

fetch 'https://github.com/prometheus/alertmanager/releases/download/v0.35.1/alertmanager-web-ui-0.35.1.tar.gz' \
    'c1d5fc13bcfe8acac52993ce77378f60507c04a933182feb99524f948d6b1dd4' \
    "$work/web-ui.tar.gz"
tar -xzf "$work/web-ui.tar.gz" -C "$source/ui/app"

go="$BUILD_ROOT/go/go/bin/go"
export CGO_ENABLED=0 GOOS=linux GOARCH=amd64 GOAMD64=v1 GOTOOLCHAIN=local
export GOCACHE="$work/go-cache" GOMODCACHE="$work/modules" GOMAXPROCS="$JOBS"
(
    cd "$source"
    "$go" mod download
    "$go" mod verify
    "$go" build -p "$JOBS" -mod=readonly -trimpath -buildvcs=false \
        -ldflags='-s -w -X github.com/prometheus/common/version.Version=0.35.1' \
        -o "$work/alertmanager" ./cmd/alertmanager
    "$go" build -p "$JOBS" -mod=readonly -trimpath -buildvcs=false \
        -ldflags='-s -w -X github.com/prometheus/common/version.Version=0.35.1' \
        -o "$work/amtool" ./cmd/amtool
)

copy "$work/alertmanager" bin/alertmanager
copy "$work/amtool" bin/amtool
chmod 755 "$payload/bin/alertmanager" "$payload/bin/amtool"
"$CC" -O2 -std=c11 -Wall -Wextra -Werror "$port/start.c" -o "$payload/bin/alertmanager-start"
copy "$port/alertmanager.yml" etc/alertmanager/alertmanager.yml
copy "$port/service" etc/services/alertmanager
copy "$source/LICENSE" usr/share/licenses/alertmanager/LICENSE
