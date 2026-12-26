# recipe.sh: Упаковать закреплённый musl runtime и доверенные сертификаты
# Автор: Елчинян Арен Артурович, 2026
# Подсистема: сборка пакетов
# Первое изменение: 18.10.2026, последнее изменение: 18.10.2026
# Статус доступа: общедоступный

source_dir="$work/source-$(jq -r .version "$spec")"
mkdir -p "$source_dir"

while IFS=$'\t' read -r filename url sha; do
	archive="$work/downloads/${url##*/}"
	fetch "$url" "$sha" "$archive"
	bsdtar --options=read_concatenated_archives -xf "$archive" -C "$source_dir" --include 'usr/*'
done < <(jq -r '.assets[] | [.name,.url,.sha256] | @tsv' "$spec")

java=usr/lib/jvm/java-21-openjdk

while IFS= read -r -d '' file; do
	[[ -f $file ]] ||
		continue
	resolved=$(realpath "$file")
	[[ $resolved == "$source_dir/"* ]] ||
		continue
	copy "$file" "${file#"$source_dir/"}"
done < <(find "$source_dir/$java" \( -type f -o -type l \) -print0)

for file in libz.so.1 libgcc_s.so.1 libstdc++.so.6; do
	copy "$source_dir/usr/lib/$file" "$java/lib/$file"
done

# Записать стандартный JKS с постоянными датами без приватных ключей
mkdir -p "$payload/$java/lib/security"
java "$ROOT/build/TrustStore.java" "$SDK/apps/apps/common/tls/ca-certificates.crt" \
	"$payload/$java/lib/security/cacerts"

# JDK ожидает dual-stack Linux, а сетевой стек SynapseOS пока не принимает mapped IPv4 в IPv6 сокете
mv "$payload/$java/bin/java" "$payload/$java/bin/java.real"
"$CC" -O2 -Wall -Wextra -Werror -Wl,--build-id=none '-DJAVA_HOME="/usr/lib/jvm/java-21-openjdk"' \
	'-DJAVA_INJECT_IPV4=1' '-DJAVA_TOOL="/usr/lib/jvm/java-21-openjdk/bin/java.real"' \
	"$port/launch.c" -o "$payload/$java/bin/java"
"$CC" -O2 -Wall -Wextra -Werror -Wl,--build-id=none '-DJAVA_HOME="/usr/lib/jvm/java-21-openjdk"' \
	"$port/launch.c" -o "$payload/bin/java"
for tool in javac jar; do
	"$CC" -O2 -Wall -Wextra -Werror -Wl,--build-id=none \
		'-DJAVA_HOME="/usr/lib/jvm/java-21-openjdk"' \
		"-DJAVA_TOOL=\"/usr/lib/jvm/java-21-openjdk/bin/$tool\"" \
		"$port/launch.c" -o "$payload/bin/$tool"
done
copy "$port/help.md" usr/share/doc/openjdk/README.md
