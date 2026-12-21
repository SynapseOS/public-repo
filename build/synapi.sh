# synapi.sh: статическая libc для SynAPI и POSIX
# Автор изменений: Елчинян Арен Артурович, 2026
# Архитектура: AMD64, подсистема: публичные пакеты
# Первое и последнее изменение: 21.12.2026
# Доступ: общедоступный
build_synapi_libc() {
	local stage=$1 previous=$PWD
	mkdir -p "$stage/apps/apps/common"
	cp "$ROOT/sdk/apps/apps/common/"{musl-cc,apps.ld} "$stage/apps/apps/common/"
	cp -a "$ROOT/sdk/apps/musl" "$stage/apps/"
	cd "$stage/apps/musl"
	patch -p1 --batch --fuzz=0 <"$ROOT/sdk/apps/synlibc/musl-synapi.patch"
	sh ./configure --target=x86_64-synapse --disable-shared --disable-wrapper \
		CC=gcc AR=ar RANLIB=ranlib CROSS_COMPILE= CFLAGS='-Os -pipe -fno-stack-protector'
	make -j"$JOBS"
	export CC="$stage/apps/apps/common/musl-cc"
	"$CC" -Os -Wall -Wextra -Werror -I"$ROOT/sdk/include" -iquote "$ROOT/sdk/apps/synlibc/include" \
		-c "$ROOT/sdk/apps/synlibc/dual.c" -o lib/synapi.o
	ar rcs lib/libc.a lib/synapi.o
	cd "$previous"
}
