# recipe.sh: упаковка закреплённых библиотек GLX и Mesa для glibc
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: Linux x86_64
# Подсистема: сборка пакетов
# Первое изменение: 02.12.2026, последнее изменение: 11.12.2026
# Статус доступа: общедоступный

if [[ $TARGET_ARCH != x86_64 ]]; then
	echo 'glibc-graphics supports x86_64 only' >&2
	exit 1
fi

command -v dpkg-deb >/dev/null
jq -e '.assets | length > 0 and
    (map(.package) | length == (unique | length)) and
    all(.[]; (.package | test("^[a-z0-9][a-z0-9+.-]*$")) and
        (.url | startswith("https://")) and (.sha256 | test("^[a-f0-9]{64}$")))' "$spec" >/dev/null
root="$work/unpack"
rm -rf -- "$root"
mkdir -p "$work/downloads" "$root"

# Debian использует собственные зависимости glibc, системные библиотеки musl не подменяем
while IFS=$'\t' read -r package version url digest; do
	archive="$work/downloads/$package.deb"
	fetch "$url" "$digest" "$archive"
	[[ $(dpkg-deb -f "$archive" Package) == "$package" ]]
	[[ $(dpkg-deb -f "$archive" Version) == "$version" ]]
	[[ $(dpkg-deb -f "$archive" Architecture) == amd64 ]]
	dpkg-deb -x "$archive" "$root"

	while IFS=$'\t' read -r origin target; do
		[[ $origin == usr/lib/x86_64-linux-gnu/* && $origin != *..* ]]
		[[ $target =~ ^(dri/|dri-iris/)?[a-zA-Z0-9._+-]+$ && $target != *..* ]]
		copy "$root/$origin" "usr/lib/glibc-graphics/$target"
	done < <(jq -r --arg package "$package" '.assets[] | select(.package==$package) |
        .files[] | [.source,.target] | @tsv' "$spec")

done < <(jq -r '.assets[] | [.package,.version,.url,.sha256] | @tsv' "$spec")

copy "$root/usr/bin/glxinfo.x86_64-linux-gnu" bin/glibc-glxinfo
chmod 755 "$payload/bin/glibc-glxinfo"

# Общие каталоги лицензий могут принадлежать отдельному пакету Debian
while IFS= read -r package; do
	license="$root/usr/share/doc/$package/copyright"
	[[ -f $license ]]
	copy "$license" "usr/share/licenses/glibc-graphics/$package.copyright"
done < <(jq -r '.assets[].package' "$spec")

for license in "$root"/usr/share/common-licenses/*; do
	copy "$license" "usr/share/common-licenses/${license##*/}"
done

copy "$port/launch.sh" bin/glibc-graphics
chmod 755 "$payload/bin/glibc-graphics"
copy "$spec" usr/share/glibc-graphics/port.json
bash "$port/check.sh" "$payload"
