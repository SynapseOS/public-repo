# recipe.sh: сборка утилиты беспроводной сети
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: пакет SynapseOS
# Описание: Упаковка /bin/wifi
# Подсистема: беспроводная сеть
# Первое изменение: 16.11.2026, последнее изменение: 16.11.2026
# Доступ: общедоступный

if [[ $TARGET_ARCH == x86_64 ]]; then
	(
		set -eu
		mkdir -p "$work" "$payload/bin"
		stage=$(mktemp -d "$work/compile.XXXXXXXX")
		trap 'rm -r -- "$stage"' EXIT
		source "$ROOT/build/synapi.sh"
		build_synapi_libc "$stage"
		"$CC" -std=gnu11 -O2 -Wall -Wextra -Werror -DSYN_WIFI_NATIVE -I"$ROOT/sdk/include" \
			"$ROOT/sdk/apps/apps/wifi/wifi.c" -o "$payload/bin/wifi"
		chmod 755 "$payload/bin/wifi"
	)
else
	make -C "$SDK/apps/apps/wifi"
	copy "$SDK/apps/apps/apps-bin/wifi" bin/wifi
fi
copy "$port/files/hw-report" bin/hw-report
chmod 755 "$payload/bin/hw-report"
copy "$port/files/wifi" usr/libexec/wifi-auto
mkdir -p "$payload/etc/services"
printf '%s\n' 'exec /bin/bash /usr/libexec/wifi-auto' > "$payload/etc/services/wifi"
chmod 700 "$payload/etc/services/wifi"
chmod 755 "$payload/usr/libexec/wifi-auto"
copy "$port/files/netcheck" usr/libexec/netcheck-auto
printf '%s\n' 'exec /bin/bash /usr/libexec/netcheck-auto' > "$payload/etc/services/netcheck"
chmod 700 "$payload/etc/services/netcheck"
chmod 755 "$payload/usr/libexec/netcheck-auto"
