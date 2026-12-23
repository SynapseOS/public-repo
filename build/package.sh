#!/bin/bash
# package.sh: сборка пакета по закреплённому рецепту
# Автор: Елчинян Арен Артурович, 2026
# Подсистема: сборка пакетов
# Первое изменение: 18.10.2026, последнее изменение: 01.11.2026
# Статус доступа: общедоступный

set -euo pipefail
source "$ROOT/build/common.sh"

: "${TMPDIR:=$ROOT/.work/tmp}"
mkdir -p "$TMPDIR"
export TMPDIR

export SYNAPSE_LINK_MODE=static
if [[ ${1:-} == --config ]]; then
	mkdir -p "$BUILD_ROOT"
	exec 8>"$BUILD_ROOT/.build-config.lock"
	flock 8
	package_cache config
	exit 0
fi
cache_action=
if [[ ${1:-} == --verify || ${1:-} == --start || ${1:-} == --record ]]; then
	cache_action=${1#--}
	shift
fi
name=${1:?Package name required}
[[ $name =~ ^[a-z0-9_-]+$ ]]
port="$ROOT/pkgs/$name"
spec="$port/port.json"
work="$BUILD_ROOT/$name"
payload="$work/payload"

if package_uses_glibc "$port/manifest.json"; then
	export SYNAPSE_LINK_MODE=dynamic
fi

mkdir -p "$work"
exec 9>"$work/build.lock"
flock 9
if [[ -z $cache_action ]] && package_cache verify "$name"; then
	exit 0
fi
if [[ -n $cache_action ]]; then
	package_cache "$cache_action" "$name"
	exit 0
fi
package_cache start "$name"

case "$name" in
	nmap-nse-* | nmap-nselib | open-posix-testsuite-data-* | wayland-client | xkeyboard-config)
		test -s "$OUT/$name.manifest.json"
		package_cache record "$name"
		exit 0
		;;
esac

rm -rf -- "$payload"
mkdir -p "$payload/bin"
CC="$SDK/apps/apps/common/musl-cc"
export CC

if [[ -f $ROOT/pkgs/$name/recipe.sh ]]; then
	source "$ROOT/pkgs/$name/recipe.sh"
	pack
	package_cache record "$name"
	exit
fi

prepare

# Старые {root} пути рецептов продолжают обозначать общий корень SDK и пакетов
substitute() {
	local text=$1 compiler_headers
	text=${text//\{root\}\/.sdk\//"$SDK/"}
	text=${text//\{root\}\/apps\//"$SDK/apps/"}
	text=${text//\{root\}\/pkgs\/.work\//"$BUILD_ROOT/"}
	if [[ $TARGET_ARCH == aarch64 ]]; then
		if [[ $text == linux-x86_64 ]]; then text=linux-aarch64; fi
		text=${text//--host=x86_64-linux-musl/--host=aarch64-linux-musl}
		text=${text//--build=x86_64-linux-gnu/--build=$(gcc -dumpmachine)}
	fi
	text=${text//\{root\}/$ROOT}
	if [[ $TARGET_ARCH == aarch64 ]]; then
		compiler_headers=$("${ARM64_CC:-clang}" --print-resource-dir)/include
	else
		compiler_headers=$(gcc -print-file-name=include)
	fi
	text=${text//\{gcc_headers\}/$compiler_headers}
	printf '%s' "$text"
}

# Прочитать массив аргументов без eval и потери пробелов
args() {
	local field=$1 item
	arguments=()

	while IFS= read -r -d '' item; do
		arguments+=("$(substitute "$item")")
	done < <(jq -j "$field | .[] | ., \"\\u0000\"" "$spec")
}

flags=()
args '.cflags // ["-O2", "-D__synapse__"]'
flags=("${arguments[@]}")
if [[ $name == gawk && $TARGET_ARCH == aarch64 ]]; then
	flags+=(-O1)
fi
export CFLAGS LDFLAGS PKG_CONFIG=false
printf -v CFLAGS '%q ' "${flags[@]}"
LDFLAGS='-static -Wl,--gc-sections'

while IFS=$'\t' read -r key value; do
	[[ $key =~ ^[a-zA-Z_][a-zA-Z_0-9]*$ ]]
	export "$key=$(substitute "$value")"
done < <(jq -r '.configure_environment // {} | to_entries[] | [.key,.value] | @tsv' "$spec")

if jq -e '.configure' "$spec" >/dev/null; then
	args '.configure'

	(
		cd "$source" &&
			"${arguments[@]}"
	)

	args '.make_targets'
	make -C "$source" -j"$JOBS" "${arguments[@]}"

	while IFS=$'\t' read -r destination origin; do
		if [[ -d $source/$origin ]]; then
			while IFS= read -r -d '' file; do
				copy "$file" "$destination/${file#"$source/$origin/"}"
			done \
				< <(find "$source/$origin" -type f -name '*.h' -print0)
		else
			copy "$source/$origin" "$destination"
		fi
	done < <(jq -r '.files | to_entries[] | [.key,.value] | @tsv' "$spec")
else
	system=$(jq -r '.build_system // "direct"' "$spec")

	case "$system" in
		configure)
			args '.configure_args'

			(
				cd "$source" &&
					./configure "${arguments[@]}"
			)
			;;
		make | direct)
			;;
		*)
			echo "Unknown build system: $system" >&2
			exit 1
			;;
	esac

	if [[ $system == direct ]]; then
		args '.sources'

		(
			cd "$source" &&
				"$CC" "${flags[@]}" "${arguments[@]}" -Wl,--gc-sections \
					-o "$payload/bin/$(jq -r '.binary // .name' "$spec")"
		)
	else
		args '.make_args // []'
		make_args=("${arguments[@]}")
		args '.make_targets // []'
		make -C "$source" -j"$JOBS" "${make_args[@]}" "${arguments[@]}"

		while IFS=$'\t' read -r destination origin; do
			copy "$source/$origin" "$destination"
		done \
			< <(jq -r '. as $s | (.binaries // {("bin/"+(.binary // .name)):
                (.binary_source // .binary // .name)}) | to_entries[] | [.key,.value] | @tsv' "$spec")
	fi
fi

if jq -e .license_file "$spec" >/dev/null; then
	license=$(jq -r .license_file "$spec")
	copy "$source/$license" "usr/share/licenses/$name/$(basename "$license")"
fi

while IFS=$'\t' read -r destination origin; do
	copy "$(substitute "{root}/$origin")" "$destination"
done \
	< <(jq -r '.additional_files // {} | to_entries[] | [.key,.value] | @tsv' "$spec")

while IFS= read -r -d '' binary; do
	if readelf -l -d "$binary" 2>/dev/null | grep -Eq 'INTERP|\(NEEDED\)'; then
		if ! package_uses_glibc "$port/manifest.json"; then
			echo "Unexpected dynamic executable: $binary" >&2
			exit 1
		fi

		if ! readelf -l "$binary" 2>/dev/null |
			grep -F '[Requesting program interpreter: /lib/ld-linux-x86-64.so.2]' >/dev/null; then
			echo "Unexpected dynamic interpreter: $binary" >&2
			exit 1
		fi
	fi

	chmod 755 "$binary"
done < <(find "$payload/bin" -type f -print0)

pack
package_cache record "$name"
