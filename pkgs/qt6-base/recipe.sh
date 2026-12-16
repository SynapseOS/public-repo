# recipe.sh: подготовить musl Qt и собрать проверку Qt Widgets
# Автор: Елчинян Арен Артурович, 2026, архитектура x86_64, ABI musl и Linux
# Подсистема: графические пакеты
# Первое изменение: 18.10.2026, последнее изменение: 15.12.2026
# Статус доступа: общедоступный, MIT

source "$port/runtime.sh"
qt_import_assets
rm -f -- "$work/stage/usr/lib/libcurl.so.4" "$work/metadata/libcurl.txt"
ln -sfn libssl.so.3 "$work/stage/usr/lib/libssl.so"
ln -sfn libcrypto.so.3 "$work/stage/usr/lib/libcrypto.so"

curl_source="$work/curl-source"
rm -rf -- "$curl_source"
mkdir -p "$curl_source"
tar -xf "$BUILD_ROOT/libcurl/source.tar" -C "$curl_source" --strip-components=1
(
	cd "$curl_source"
	SYNAPSE_LINK_MODE=dynamic CC="$CC" CFLAGS='-O2 -Werror -fPIC -pthread' \
		CPPFLAGS="-D_GNU_SOURCE -D__synapse__ -I$BUILD_ROOT/openssl/payload/usr/include" \
		LDFLAGS="-L$work/stage/usr/lib -Wl,-rpath-link,$work/stage/usr/lib -pthread" \
		PKG_CONFIG=false ac_cv_func_getifaddrs=no ac_cv_func_eventfd=no \
		./configure --build=x86_64-linux-gnu --host=x86_64-linux-musl \
			--prefix=/usr --enable-shared --disable-static --disable-threaded-resolver \
			--disable-ares --disable-ipv6 --disable-ldap --disable-ldaps \
			--disable-rtsp --disable-dict --disable-telnet --disable-tftp \
			--disable-smb --disable-pop3 --disable-imap --disable-smtp \
			--disable-gopher --disable-mqtt --disable-ftp \
			--without-libpsl --without-libidn2 --without-librtmp \
			--without-nghttp2 --without-nghttp3 --without-ngtcp2 \
			--without-libssh2 --without-zstd --without-brotli --without-zlib \
			--with-openssl --with-ca-bundle=/etc/ssl/certs/ca-certificates.crt \
			--without-ca-path
	make -j"$JOBS" -C lib
)
copy "$curl_source/lib/.libs/libcurl.so.4" usr/lib/qt6/runtime/libcurl.so.4
copy "$curl_source/COPYING" usr/share/licenses/qt6-base/curl/COPYING
copy "$ROOT/pkgs/libcurl/port.json" usr/share/licenses/qt6-base/curl/port.json

pcre2_source="$work/pcre2-source"
rm -f -- "$work/stage/usr/lib/libpcre2-8.so.0" "$work/stage/usr/lib/libpcre2-16.so.0" \
	"$work/metadata/pcre2.txt" "$work/metadata/libpcre2-16.txt"
rm -rf -- "$pcre2_source"
mkdir -p "$pcre2_source"
tar -xf "$BUILD_ROOT/pcre2/source.tar" -C "$pcre2_source" --strip-components=1
(
	cd "$pcre2_source"
	SYNAPSE_LINK_MODE=dynamic CC="$CC" CFLAGS='-O2 -Werror -fPIC -D__synapse__' \
		./configure --build=x86_64-linux-gnu --host=x86_64-linux-musl \
			--prefix=/usr --enable-shared --disable-static --disable-jit \
			--enable-unicode --enable-pcre2-8 --enable-pcre2-16 --disable-pcre2-32 \
			--disable-pcre2grep-libz --disable-pcre2grep-libbz2 \
			--disable-pcre2test-libreadline --disable-pcre2test-libedit
	make -j"$JOBS" libpcre2-8.la libpcre2-16.la
)
copy "$pcre2_source/.libs/libpcre2-8.so.0" usr/lib/qt6/runtime/libpcre2-8.so.0
copy "$pcre2_source/.libs/libpcre2-16.so.0" usr/lib/qt6/runtime/libpcre2-16.so.0
copy "$pcre2_source/LICENCE.md" usr/share/licenses/qt6-base/pcre2/LICENCE.md
copy "$ROOT/pkgs/pcre2/port.json" usr/share/licenses/qt6-base/pcre2/port.json

# Использовать FreeType из сборки Weston с прежним SONAME
weston_sdk="$BUILD_ROOT/weston/sdk/usr"
ln -sfn "$weston_sdk/lib/libfreetype.so.6" "$work/stage/usr/lib/libfreetype.so.6"

for file in "$work/stage/usr/lib/"libQt6*.so.6; do
	case "$(basename "$file")" in
		*Wayland* | *WlShell*)
			continue
			;;
	esac

	copy "$file" "usr/lib/qt6/runtime/$(basename "$file")"
done

for directory in imageformats iconengines tls; do
	for file in "$work/stage/usr/lib/qt6/plugins/$directory/"*.so; do
		copy "$file" "usr/lib/qt6/plugins/$directory/$(basename "$file")"
	done
done

for plugin in libqoffscreen.so libqminimal.so; do
	copy "$work/stage/usr/lib/qt6/plugins/platforms/$plugin" "usr/lib/qt6/plugins/platforms/$plugin"
done

# ICU в Alpine хранит таблицы сортировки и форматов отдельно от библиотеки
for filepath in "$work/stage"/usr/share/icu/*/icudt*l.dat; do
	copy "$filepath" "${filepath#"$work/stage/"}"
done

mkdir -p "$payload/usr/share/fonts"
cp -rL "$work/stage/usr/share/fonts/opensans" "$payload/usr/share/fonts/"
qt_runtime_dependencies usr/lib/qt6/runtime
qt_remove_provided "$payload/usr/lib/qt6/runtime" "$BUILD_ROOT/qt6-llvm-runtime/payload/usr/lib/qt6/llvm"
qt_use_system_wayland_egl "$payload/usr/lib/qt6/runtime"
ln -sfn "$SDK/apps/musl/lib/libc.so" "$work/stage/usr/lib/libc.musl-x86_64.so.1"
probe="$work/stage"
cppflags=(-std=c++20 -O2 -Wall -Wextra -Werror
	-I"$BUILD_ROOT/mesa/payload/usr/include"
	-I"$probe/usr/include/qt6" -I"$probe/usr/include/qt6/QtWidgets"
	-I"$probe/usr/include/qt6/QtGui" -I"$probe/usr/include/qt6/QtCore")
linkpaths="$payload/usr/lib/qt6/runtime:$BUILD_ROOT/qt6-llvm-runtime/payload/usr/lib/qt6/llvm"
linkpaths+=":$probe/usr/lib:$probe/usr/lib/libproxy:$BUILD_ROOT/weston/payload/usr/lib/weston/runtime"
mkdir -p "$payload/usr/libexec/qt6"
bash "$ROOT/build/cxx-shared.sh" "${cppflags[@]}" "$port/smoke.cpp" \
	-L"$probe/usr/lib" -Wl,-rpath-link,"$linkpaths" -Wl,--no-allow-shlib-undefined \
	-lQt6Widgets -lQt6Gui -lQt6OpenGL -lQt6Core -lQt6DBus \
	"$probe/usr/lib/libdouble-conversion.so.3" -o "$payload/usr/libexec/qt6/qt6-smoke"
"$CC" -O2 -Wall -Wextra -Werror -Wl,--build-id=none "$port/launch.c" -o "$payload/bin/qt6-smoke"

for test in shm-probe local-socket-probe wait-probe; do
	"$CC" -O2 -Wall -Wextra -Werror -Wl,--build-id=none "$port/$test.c" -o "$payload/bin/qt6-$test"
done

for test in process-probe network-probe; do
	bash "$ROOT/build/cxx-shared.sh" "${cppflags[@]}" -I"$probe/usr/include/qt6/QtNetwork" \
		"$port/$test.cpp" -L"$probe/usr/lib" -Wl,-rpath-link,"$linkpaths" \
		-Wl,--no-allow-shlib-undefined -lQt6Network -lQt6Core \
		"$probe/usr/lib/libdouble-conversion.so.3" -o "$payload/usr/libexec/qt6/$test"
	"$CC" -O2 -Wall -Wextra -Werror -Wl,--build-id=none \
		"-DAPPLICATION_PATH=\"/usr/libexec/qt6/$test\"" "$port/launch.c" -o "$payload/bin/qt6-$test"
done

qt_license_metadata
for license in LICENSE.TXT FTL.TXT; do
	copy "$BUILD_ROOT/weston/payload/usr/share/licenses/freetype/$license" "usr/share/licenses/qt6-base/freetype/$license"
done
copy "$port/README.md" usr/share/doc/qt6-base/README.md
