# recipe.sh: Упаковать проверенный статический выпуск restic
# Автор: Елчинян Арен Артурович, 2026, x86_64, Linux amd64 ABI
# Подсистема: резервное копирование
# Первое изменение: 23.10.2026, последнее изменение: 23.10.2026
# Статус доступа: общедоступный

prepare

fetch 'https://github.com/restic/restic/releases/download/v0.20.0/restic_0.20.0_linux_amd64.bz2' \
	'0ccd9fa7885074a24603b051e01bf9bd8b5e45d6a1791e9d9887e9e9372107f7' \
	"$work/restic-linux-amd64.bz2"

bzip2 -dc "$work/restic-linux-amd64.bz2" > "$work/restic"
copy "$work/restic" bin/restic
chmod 755 "$payload/bin/restic"
copy "$source/LICENSE" usr/share/licenses/restic/LICENSE
