# recipe.sh: Собрать Gitea из исходников с обновлённым Go
# Автор: Елчинян Арен Артурович, 2026, x86_64, Linux amd64 ABI
# Подсистема: сервер Git
# Первое изменение: 23.10.2026, последнее изменение: 15.12.2026
# Статус доступа: общедоступный

prepare

fetch 'https://dl.gitea.com/gitea/28.4.0/gitea-28.4.0-linux-amd64.xz' \
	'0b60b8efd1c7d948d927ef29e849d7263eb000c3cb2ae5d4303e3ecbdeaaa237' \
	"$work/gitea-linux-amd64.xz"

xz -dc "$work/gitea-linux-amd64.xz" > "$work/gitea-assets"
chmod 755 "$work/gitea-assets"
"$work/gitea-assets" embedded extract --destination "$source" --overwrite '**' > "$work/assets.log"

export CGO_ENABLED=0 GOOS=linux GOARCH=amd64 GOAMD64=v1 GOTOOLCHAIN=local
export GOCACHE="$work/go-cache" GOMODCACHE="$work/modules" GOMAXPROCS="$JOBS"
go="$BUILD_ROOT/go/go/bin/go"
(
	cd "$source"
	"$go" mod download
	"$go" mod verify
	"$go" generate -tags bindata ./modules/public ./modules/options ./modules/templates ./modules/migration
	"$go" build -p "$JOBS" -mod=readonly -trimpath -buildvcs=false -tags bindata \
		-ldflags='-s -w -X main.Version=28.4.0' -o "$work/gitea" .
)

copy "$work/gitea" bin/gitea
chmod 755 "$payload/bin/gitea"
copy "$port/app.ini" etc/gitea/app.ini
copy "$port/service" etc/services/gitea
copy "$source/LICENSE" usr/share/licenses/gitea/LICENSE
