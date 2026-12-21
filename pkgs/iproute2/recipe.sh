# recipe.sh: статическая сборка iproute2 для SynAPI и POSIX
# Автор изменений: Елчинян Арен Артурович, 2026
# Архитектура: AMD64, подсистема: публичные пакеты
# Первое и последнее изменение: 21.12.2026
# Доступ: общедоступный
[[ $TARGET_ARCH == x86_64 ]] || { echo 'iproute2 requires AMD64' >&2; exit 1; }
for tool in bison flex m4; do
	command -v "$tool" >/dev/null || { echo "Missing build tool: $tool" >&2; exit 1; }
done
prepare
(
	set -eu
	export LC_ALL=C
	# Распаковываем зависимости отдельно от общего SDK.
	for dep in libmnl db; do
		fetch "$(jq -r ".$dep.source" "$spec")" "$(jq -r ".$dep.sha256" "$spec")" "$work/$dep.tar"
	done
	stage=$(mktemp -d "$work/compile.XXXXXXXX")
	trap 'rm -r -- "$stage"' EXIT
	mkdir -p "$stage"/{libmnl,db,headers,apps/apps/common}
	for dep in libmnl db; do
		bsdtar -xf "$work/$dep.tar" --strip-components 1 -C "$stage/$dep"
	done
	for dir in linux asm-generic mtd; do
		ln -s "/usr/include/$dir" "$stage/headers/$dir"
	done
	ln -s "/usr/include/$(gcc -dumpmachine)/asm" "$stage/headers/asm"
	source "$ROOT/build/synapi.sh"
	build_synapi_libc "$stage"
	cd "$stage/libmnl"
	echo '#define HAVE_VISIBILITY_HIDDEN 1' >config.h
	"$CC" -I. -Iinclude -I"$stage/headers" -O2 -c src/*.c
	ar rcs libmnl.a ./*.o
	cd "$stage/db/build_unix"
	cp "$stage/libmnl/build-aux/config.sub" ../dist/config.sub
	CFLAGS='-Os -D_GNU_SOURCE -ffunction-sections -fdata-sections' sh ../dist/configure \
		--host=x86_64-linux-musl --build="$(gcc -dumpmachine)" --enable-compat185 \
		--disable-shared --disable-replication --disable-queue --disable-partition --disable-cryptography
	make -j"$JOBS" libdb.a
	cd "$source"
	cat >config.mk <<CFG
YACC:=bison
HAVE_MNL:=y
HAVE_BERKELEY_DB:=y
CONF_COLOR:=COLOR_OPT_NEVER
TC_CONFIG_NO_XT:=y
CFLAGS += -DHAVE_HANDLE_AT -DHAVE_SETNS -DHAVE_LIBMNL -I$ROOT/sdk/include -I$stage/libmnl/include -idirafter $stage/headers -idirafter $(gcc -print-file-name=include)
LDLIBS += $stage/libmnl/libmnl.a
LDFLAGS += -L$stage/db/build_unix
CFG
	# TARGET_ARCH в неявных правилах GNU Make попадает в команду компиляции.
	opts=(TARGET_ARCH= CC="$CC" HOSTCC=gcc SHARED_LIBS=n SBINDIR=/bin LIBDIR=/usr/lib DBM_INCLUDE="$stage/db/build_unix")
	make -j"$JOBS" "${opts[@]}"
	make "${opts[@]}" DESTDIR="$stage/root" install
	# Формат spkg поддерживает только каталоги и обычные файлы.
	cp -RL "$stage/root/." "$payload/"
	for program in "$payload"/bin/*; do
		[[ $program == */routel ]] && continue
		readelf -h "$program" >/dev/null
		nm "$program" | grep ' T __syn_dispatch$' >/dev/null
		strip -s "$program"
	done
	copy "$source/COPYING" usr/share/licenses/iproute2/COPYING
	copy "$stage/libmnl/COPYING" usr/share/licenses/iproute2/libmnl-COPYING
	copy "$stage/db/LICENSE" usr/share/licenses/iproute2/db-LICENSE
)
