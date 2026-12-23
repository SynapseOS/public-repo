#!/bin/bash
# common.sh: загрузка, подготовка и упаковка публичных пакетов
# Автор: Елчинян Арен Артурович, 2026
# Подсистема: сборка пакетов
# Первое изменение: 18.10.2026, последнее изменение: 03.12.2026
# Статус доступа: общедоступный

set -euo pipefail
export LC_ALL=C.UTF-8
: "${ROOT:?}" "${BUILD_ROOT:?}" "${OUT:?}" "${SDK:?}"

# Загрузить закреплённый файл, проверить также ранее загруженные данные
fetch() {
	local url=$1 sum=$2 dest=$3 cached
	[[ $sum =~ ^[a-f0-9]{64}$ ]] ||
		{
			echo 'Invalid SHA-256' >&2
			return 1
		}
	mkdir -p "$(dirname "$dest")"
	cached=${SYN_SOURCE_CACHE:-}/${dest#"$BUILD_ROOT/"}

	if [[ ! -f $dest ]]; then
		if [[ -n ${SYN_SOURCE_CACHE:-} && $dest == "$BUILD_ROOT/"* && -f $cached ]]; then
			cp --reflink=auto "$cached" "$dest.download"
		else
			curl --fail --location --connect-timeout 20 --max-time 900 --retry 3 \
				--proto '=https' --proto-redir '=https' "$url" -o "$dest.download"
		fi
		printf '%s  %s\n' "$sum" "$dest.download" | sha256sum --check --status
		mv "$dest.download" "$dest"
	fi

	printf '%s  %s\n' "$sum" "$dest" | sha256sum --check --status
	if [[ -n ${SYN_SOURCE_CACHE:-} && $dest == "$BUILD_ROOT/"* && $cached != "$dest" && ! -f $cached ]]; then
		mkdir -p "$(dirname "$cached")"
		cp --reflink=auto "$dest" "$cached.download.$$"
		printf '%s  %s\n' "$sum" "$cached.download.$$" | sha256sum --check --status
		mv "$cached.download.$$" "$cached"
	fi
}

# Скопировать обычный файл с разыменованием ссылки
copy() {
	mkdir -p "$(dirname "$payload/$2")"
	cp -L -- "$1" "$payload/$2"
}

# Проверить явный выбор glibc в манифесте пакета
package_uses_glibc() {
	local manifest=$1
	jq -e '.name=="glibc" or any(.depends[]; test("^glibc( |$)"))' "$manifest" >/dev/null
}

package_cache() {
	python3 - "$1" "${2:-}" <<'PY'
import glob
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

mode = sys.argv[1]
name = sys.argv[2]
root = Path(os.environ['ROOT'])
build_root = Path(os.environ['BUILD_ROOT'])
out = Path(os.environ['OUT'])
sdk = Path(os.environ['SDK'])
config_path = build_root / '.build-config.json'
receipt = build_root / name / '.cache.json' if name else None
started = build_root / name / '.cache-input' if name else None


def digest(path):
    result = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            result.update(block)
    return result.hexdigest()


def fingerprint(value):
    return hashlib.sha256(
        json.dumps(value, sort_keys=True, separators=(',', ':'), ensure_ascii=True).encode()
    ).hexdigest()


def paths_digest(paths, source_only=False):
    result = hashlib.sha256()
    for path in sorted({Path(p) for p in paths}, key=str):
        if source_only and 'apps-bin' in path.parts:
            continue
        if path.is_symlink():
            body = {'link': os.readlink(path)}
        elif path.is_dir():
            body = {
                str(item.relative_to(path)): (
                    {'link': os.readlink(item)}
                    if item.is_symlink()
                    else {'sha256': digest(item), 'mode': item.stat().st_mode & 0o777}
                )
                for item in sorted(path.rglob('*'), key=str)
                if (item.is_file() or item.is_symlink())
                and (not source_only or (
                    not {'obj', 'apps-bin', 'build-synapse', '__pycache__'}.intersection(item.relative_to(path).parts)
                    and item.suffix not in ('.o', '.d')
                ))
            }
        elif path.is_file():
            body = {'sha256': digest(path), 'mode': path.stat().st_mode & 0o777}
        else:
            body = {'missing': True}
        result.update(str(path).encode())
        result.update(b'\0')
        result.update(json.dumps(body, sort_keys=True).encode())
        result.update(b'\0')
    return result.hexdigest()


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    encoded = (json.dumps(value, sort_keys=True) + '\n').encode()
    if path.is_file() and path.read_bytes() == encoded:
        return
    temporary = path.with_name(path.name + '.' + str(os.getpid()) + '.tmp')
    temporary.write_bytes(encoded)
    os.replace(temporary, path)


def shared_paths():
    paths = [root / 'Makefile', root / 'build/dependencies.mk']
    paths.extend(
        path for path in (root / 'build').glob('*.sh')
        if path.name not in ('repository.sh', 'repository-test.sh')
    )
    paths.extend((root / 'build').glob('*.jq'))
    paths.extend((root / 'build').glob('*.java'))
    paths.extend(
        sdk / relative
        for relative in ('apps/musl', 'apps/apps/common', 'apps/synlibc', 'apps/libs', 'include')
    )
    paths.append(build_root / 'host-tools/root')
    compiler_headers = subprocess.check_output(
        ['gcc', '-print-file-name=include'], text=True
    ).strip()
    paths.append(Path(compiler_headers))
    return paths


if mode == 'config':
    environment = {
        key: os.environ.get(key, '')
        for key in (
            'TARGET_ARCH', 'ROOT', 'SDK', 'BUILD_ROOT', 'CC', 'CXX', 'AR', 'LD',
            'CFLAGS', 'CPPFLAGS', 'LDFLAGS', 'M4', 'BISON_PKGDATADIR',
        )
    }
    environment['PATH'] = ':'.join(
        entry for entry in dict.fromkeys(os.environ.get('PATH', '').split(':'))
        if entry not in ('/usr/lib/ccache', '/usr/sbin', '/sbin')
    )
    tools = {}
    for tool in (
        'gcc', 'g++', 'clang', 'ld', 'ar', 'make', 'cmake', 'ninja', 'meson',
        'python3', 'perl', 'pkg-config', 'java', 'javac',
    ):
        resolved = shutil.which(tool)
        if resolved:
            tools[tool] = paths_digest([Path(resolved).resolve()])
    value = {
        'version': 1,
        'environment': environment,
        'inputs': paths_digest(shared_paths()),
        'tools': tools,
    }
    value['key'] = fingerprint(value)
    write_json(config_path, value)
    print('package-cache: configuration ' + value['key'][:12], flush=True)
    raise SystemExit(0)

if not name or not config_path.is_file():
    raise SystemExit(1)
config = json.loads(config_path.read_text())
port = root / 'pkgs' / name
manifest_path = port / 'manifest.json'
manifest = json.loads(manifest_path.read_text()) if manifest_path.is_file() else {}
logical_rules = []
pending = ''
for line in (root / 'build/dependencies.mk').read_text().splitlines():
    pending += line.rstrip('\\')
    if line.endswith('\\'):
        continue
    logical_rules.append(pending)
    pending = ''
dependencies = {
    item.split()[0]
    for item in manifest.get('depends', [])
}
extra_paths = [sdk / 'docs/user' / (name + '.md')]
for rule in logical_rules:
    if ':' not in rule:
        continue
    targets, inputs = rule.split(':', 1)
    if ('$(BUILD_ROOT)/' + name + '/.built') not in targets:
        continue
    dependencies.update(re.findall(r'\$\(BUILD_ROOT\)/([a-z0-9_.+-]+)/\.built', inputs))
    dependencies.update(
        token for token in inputs.split()
        if re.fullmatch(r'[a-z0-9][a-z0-9_.+-]*', token) and (root / 'pkgs' / token).is_dir()
    )
    extra_paths.extend(root / item for item in re.findall(r'\$\(ROOT\)/([^\s]+)', inputs))
package_text = '\n'.join(
    path.read_text(errors='ignore')
    for path in sorted(port.rglob('*'))
    if path.is_file()
)
references = []
for match in re.finditer(r'\$SDK/([A-Za-z0-9_./+*-]+)', package_text):
    references.append(sdk / match.group(1))
for match in re.finditer(r'\{root\}/apps/([A-Za-z0-9_./+*-]+)', package_text):
    references.append(sdk / 'apps' / match.group(1))
for match in re.finditer(r'\{root\}/\.sdk/([A-Za-z0-9_./+*-]+)', package_text):
    references.append(sdk / match.group(1))
for reference in references:
    if '*' in str(reference):
        extra_paths.extend(Path(item) for item in glob.glob(str(reference)))
    elif reference == sdk / 'apps/apps':
        extra_paths.extend(
            sdk / 'apps/apps' / item
            for item in ('Makefile', 'dropbear', 'apps-bin/dropbearmulti')
        )
    else:
        extra_paths.append(reference)
shared = shared_paths()
extra_paths = [
    path for path in extra_paths
    if not any(path == parent or parent in path.parents for parent in shared)
]
dependency_outputs = {}
for dependency in sorted(dependencies):
    if not (root / 'pkgs' / dependency).is_dir():
        continue
    dependency_receipt = build_root / dependency / '.cache.json'
    try:
        record = json.loads(dependency_receipt.read_text())
        dependency_outputs[dependency] = record['output']['tree']
    except (OSError, ValueError, KeyError, TypeError):
        dependency_outputs[dependency] = 'missing'
key = fingerprint({
    'version': 1,
    'configuration': config['key'],
    'package': paths_digest([port]),
    'extra_inputs': paths_digest(extra_paths, source_only=True),
    'dependencies': dependency_outputs,
})

if mode == 'start':
    receipt.unlink(missing_ok=True)
    write_json(started, {'key': key})
    raise SystemExit(0)


def output_state():
    description = out / (name + '.manifest.json')
    payload = build_root / name / 'payload'
    owner = name
    if name in ('wayland-client', 'xkeyboard-config'):
        owner = 'weston'
        payload = build_root / 'weston' / ('client-payload' if name == 'wayland-client' else 'xkb-payload')
    elif name.startswith('nmap-'):
        owner = 'nmap'
    elif name.startswith('open-posix-testsuite-data-'):
        owner = 'open-posix-testsuite'
    manifest_data = json.loads(description.read_text())
    if manifest_data.get('name') != name:
        raise ValueError('manifest identity')
    result = hashlib.sha256()
    result.update(description.read_bytes())
    for member in sorted(manifest_data['files'], key=lambda item: item['path']):
        relative = Path(member['path'])
        if relative.is_absolute() or '..' in relative.parts:
            raise ValueError('unsafe payload path')
        path = payload / relative
        result.update(str(relative).encode())
        if member['type'] in ('dir', 'directory'):
            if not path.is_dir():
                raise ValueError('missing payload directory')
            result.update(b'directory')
            continue
        if not path.is_file() or path.is_symlink():
            raise ValueError('missing payload file')
        actual = digest(path)
        if member.get('sha256') not in (None, actual):
            raise ValueError('payload digest')
        if member.get('size') not in (None, path.stat().st_size):
            raise ValueError('payload size')
        result.update(actual.encode())
        result.update(str(path.stat().st_mode & 0o7777).encode())
    marker = build_root / owner / ('.archive-' + name)
    archive = Path(marker.read_text().strip())
    if not archive.is_file():
        raise ValueError('missing package archive')
    return {
        'tree': result.hexdigest(),
        'archive': {'path': str(archive), 'sha256': digest(archive)},
    }


try:
    output = output_state()
    if mode == 'verify':
        record = json.loads(receipt.read_text())
        if record.get('key') != key or record.get('output') != output:
            raise ValueError('inputs or outputs changed')
    elif mode == 'record':
        initial = json.loads(started.read_text())['key'] if started.is_file() else key
        started.unlink(missing_ok=True)
        if initial != key:
            receipt.unlink(missing_ok=True)
            print('package-cache: ' + name + ' inputs changed during build', file=sys.stderr)
        else:
            write_json(receipt, {'version': 1, 'key': key, 'output': output})
            print('package-cache: ' + name + ' recorded', flush=True)
    else:
        raise ValueError('unknown cache mode')
except (OSError, ValueError, KeyError, TypeError) as error:
    if mode == 'verify':
        print('package-cache: ' + name + ' miss: ' + str(error), file=sys.stderr)
        raise SystemExit(1)
    raise
PY
}

meson_pkg_config() {
	cat >"$work/pkg-config" <<'EOF'
#!/usr/bin/python3
import re
import subprocess
import sys

process = subprocess.Popen(['/usr/bin/pkg-config', *sys.argv[1:]],
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE)
output, error = process.communicate()
sys.stdout.buffer.write(re.sub(rb'\\(?=[\x80-\xff])', b'', output))
sys.stderr.buffer.write(error)
raise SystemExit(process.returncode)
EOF
	chmod 755 "$work/pkg-config"
	export PKG_CONFIG="$work/pkg-config"
	export PKG_CONFIG_FOR_BUILD="$work/pkg-config"
}

# Подготовить закреплённые исходники в отдельном каталоге пакета
prepare() {
	local archive="$work/source.tar" patch directory
	fetch "$(jq -er .source "$spec")" "$(jq -er .sha256 "$spec")" "$archive"
	directory=$(jq -er .source_directory "$spec")
	[[ $directory =~ ^[a-zA-Z0-9_.+-]+$ && $directory != . && $directory != .. ]]
	source="$work/$directory"
	[[ $source == "$work/"* && $source != *'/../'* ]]
	rm -rf "$work/source-new"
	mkdir -p "$work/source-new"
	bsdtar -xf "$archive" -C "$work/source-new"
	[[ -d "$work/source-new/$(basename "$source")" ]]
	rm -rf -- "$source"
	mv "$work/source-new/$(basename "$source")" "$source"
	rmdir "$work/source-new"

	while IFS= read -r patch; do
		patch --binary --batch --fuzz=0 -d "$source" -p1 -i "$port/$patch"
	done < <(jq -r '.patches // [] | .[]' "$spec")
}

# Сформировать совместимый архив USTAR с manifest.json первым элементом
pack() {
	local name=${1:-$name} tree=${2:-$payload} manifest=${3:-$port/manifest.json}
	local stage="$work/pack-$name" rel mode config digest required
	[[ -d $tree && ! -L $tree ]]

	if [[ -n $(find "$tree" ! -type f ! -type d -print -quit) ]]; then
		echo 'Unsupported payload object, only regular files and directories are allowed' >&2
		return 1
	fi

	if [[ -f $SDK/docs/user/$name.md ]]; then
		mkdir -p "$tree/usr/share/help"
		cp "$SDK/docs/user/$name.md" "$tree/usr/share/help/$name.md"
	fi

	if ! package_uses_glibc "$manifest"; then
		mkdir -p "$tree/usr/share/licenses/$name"
		cp "$SDK/apps/musl/COPYRIGHT" "$tree/usr/share/licenses/$name/musl-COPYRIGHT"
	fi

	while IFS= read -r required; do
		[[ -f $tree/$required ]] ||
			{
				echo "Missing declared executable: $required" >&2
				return 1
			}
	done < <(jq -r '.files[] | select(.type=="file" and (.path|startswith("bin/"))) | .path' "$manifest")

	mkdir -p "$stage/payload" "$OUT"
	: >"$stage/files.jsonl"
	: >"$stage/order"

	while IFS= read -r -d '' file; do
		rel=${file#"$tree/"}

		if [[ $(od -An -tx1 -N4 "$file" | tr -d ' \n') == 7f454c46 ]]; then
			if [[ $TARGET_ARCH == aarch64 ]] && ! LC_ALL=C readelf -hW "$file" |
				grep -Eq 'Machine:[[:space:]]+AArch64$'; then
				echo "Foreign ELF in AArch64 package $name: $rel" >&2
				return 1
			fi
			if ! package_uses_glibc "$manifest" && readelf -d "$file" 2>/dev/null |
				grep -E '\[(libc\.so\.6|libm\.so\.6|libpthread\.so\.0|ld-linux[^]]*)\]' >/dev/null; then
				echo "Host glibc dependency in $rel" >&2
				return 1
			fi
		fi

		[[ $rel != *$'\n'* && $rel != *'/../'* && $rel != /* ]]

		[[ $rel != lib/modules/* ]]

		case "$rel" in
			bin/* | lib/* | synapse/modules/*.skm | lib64/ld-linux-x86-64.so.2 | etc/* | usr/bin/* | usr/share/* | \
				usr/lib/* | usr/include/* | usr/libexec/*)
				;;
			*)
				return 1
				;;
		esac

		case "$rel" in
			etc/setup/* | etc/dropbear/* | etc/settings.ini | etc/shadow | etc/passwd)
				return 1
				;;
		esac

		mode=420

		if [[ -x $file ]]; then
			mode=493
		fi

		case "$name:$rel" in
			sudo:bin/sudo) mode=$((04755)) ;;
			synapse-desktop:bin/synapse-temperatures) mode=$((04755)) ;;
			sudo:etc/sudoers) mode=$((0440)) ;;
		esac

		config=false

		if [[ $rel == etc/* ]]; then
			config=true
		fi

		mkdir -p "$(dirname "$stage/payload/$rel")"
		install -m "$(printf '%o' "$mode")" -- "$file" "$stage/payload/$rel"
		# Ненавижу это место
		jq -cn --arg path "$rel" --arg sha "$(sha256sum "$file" | cut -d' ' -f1)" \
			--argjson size "$(stat -c %s "$file")" --argjson mode "$mode" --argjson config "$config" \
			'{path:$path,type:"file",mode:$mode,config:$config,size:$size,sha256:$sha}' >>"$stage/files.jsonl"
		printf 'payload/%s\n' "$rel" >>"$stage/order"
	done < <(find "$tree" -type f -print0 | sort -z)

	if [[ $(wc -l <"$stage/files.jsonl") -gt 4096 ]]; then
		echo "Package $name exceeds the 4096-file manifest limit" >&2
		return 1
	fi

	jq -cs '.' "$stage/files.jsonl" >"$stage/files.json"
	jq -c --arg arch "$TARGET_ARCH" --slurpfile files "$stage/files.json" \
		'.files=$files[0] | .arch=$arch | .abi=("synapse-"+$arch+"-v1")' "$manifest" >"$stage/manifest.json"
	jq -e -L "$ROOT/build" --arg arch "$TARGET_ARCH" --arg owner "$name" 'include "package-policy";
        .name==$owner and check_privileged_elf and all(.files[]; package_permissions($owner)) and .format==1 and .arch==$arch and .abi==("synapse-"+$arch+"-v1") and
        (.name|test("^[a-z0-9_.-]{1,63}$")) and
        (.version|test("^[0-9]+\\.[0-9]+\\.[0-9]+-r[0-9]+$")) and
        (.kind=="application" or .kind=="library" or .kind=="tool" or .kind=="kernel") and
        (.depends|type=="array" and length<=32) and (.conflicts|type=="array" and length<=32)' \
		"$stage/manifest.json" >/dev/null

	{
		printf 'manifest.json\n'
		cat "$stage/order"
	} >"$stage/archive-order"

	tar --format=ustar --mtime=@0 --owner=0 --group=0 --numeric-owner --no-recursion \
		-C "$stage" -cf "$stage/package.tar" -T "$stage/archive-order"
	[[ $(stat -c %s "$stage/package.tar") -le 268435456 ]]
	digest=$(sha256sum "$stage/package.tar" | cut -d' ' -f1)

	if [[ -e $OUT/$digest.spkg ]] && cmp -s "$stage/package.tar" "$OUT/$digest.spkg"; then
		rm -f "$stage/package.tar"
	else
		mv -f "$stage/package.tar" "$OUT/$digest.spkg"
	fi

	cp "$stage/manifest.json" "$OUT/$name.manifest.json"
	printf '%s\n' "$OUT/$digest.spkg" >"$work/.archive-$name"
	printf '%s\n' "$OUT/$digest.spkg"
}

# Включить замыкание общих библиотек, не подмешивая libc хоста
runtime_deps() {
	local destination=$1
	shift
	local binary library candidate file
	local -a pending=()
	local -A seen=()

	while IFS= read -r -d '' file; do
		if [[ $(od -An -tx1 -N4 "$file" | tr -d ' \n') == 7f454c46 ]]; then
			pending+=("$file")
		fi
	done < <(find "$payload" -type f -print0)

	while ((${#pending[@]})); do
		binary=${pending[0]}
		pending=("${pending[@]:1}")

		while IFS= read -r library; do
			case "$library" in
				libc.so | libc.musl-* | libSDL2-2.0.so.0)
					continue
					;;
				libc.so.6 | libm.so.6 | libmvec.so.1 | ld-linux* | libpthread.so.0 | \
				libdl.so.2 | librt.so.1 | libutil.so.1 | libresolv.so.2 | \
				libnss_*.so.2 | libanl.so.1 | libBrokenLocale.so.1)
					if package_uses_glibc "$port/manifest.json"; then
						continue
					fi

					return 1
					;;
			esac

			[[ ${seen[$library]:-} == yes ]] &&
				continue
			seen[$library]=yes
			candidate=$(find "$payload" -type f -name "$library" -print -quit)

			if [[ -z $candidate ]]; then
				for directory; do
					if [[ -f $directory/$library ]]; then
						candidate="$directory/$library"
						break
					fi

					candidate=$(find "$directory" -type f -name "$library.*" -print -quit)
					[[ -n $candidate ]] &&
						break
				done

				[[ -n $candidate && -f $candidate ]] ||
					{
						echo "Missing runtime $library" >&2
						return 1
					}
				copy "$candidate" "$destination/$library"
				candidate="$payload/$destination/$library"
			fi

			pending+=("$candidate")
		done < <(readelf -d "$binary" | sed -n 's/.*(NEEDED).*\[\(.*\)\].*/\1/p')
	done
}

# Создать обычные правила Make для независимой компиляции набора исходников
compile_objects() {
	local directory=$1
	shift
	local compiler file object language
	local rules="$directory/objects.mk"
	local pending_rules="$directory/objects.mk.new"
	local -a flags=("$@")
	objects=()
	mkdir -p "$directory"
	: >"$pending_rules"

	for file in "${sources[@]}"; do
		object="$directory/$(printf '%s' "$file" | sha256sum | cut -c1-16).o"
		objects+=("$object")
		compiler="$CC"
		language=-std=c11

		if [[ $file != *.c ]]; then
			compiler="$BUILD_ROOT/mesa/cxx"
			language=-std=c++11
		fi

		printf '%s: %s %s\n\t' "$object" "$file" "$rules" >>"$pending_rules"
		printf '%q ' "$compiler" -O2 -fPIC -fvisibility=hidden "$language" "${flags[@]}" \
			-MMD -MP -MF "$object.d" -c "$file" -o "$object" >>"$pending_rules"
		printf '\n' >>"$pending_rules"
	done

	printf 'all: %s\n' "${objects[*]}" >>"$pending_rules"
	printf '%s\n' "-include $directory/*.d" >>"$pending_rules"

	if ! cmp -s "$pending_rules" "$rules"; then
		mv "$pending_rules" "$rules"
	fi

	make -f "$rules" -j"$JOBS" all
}
