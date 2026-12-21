# recipe.sh: Собрать Mesa OpenGL, EGL/Wayland и LLVM для musl
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: synapse-x86_64-v1
# Подсистема: сборка пакетов
# Первое изменение: 18.10.2026, последнее изменение: 21.12.2026
# Статус доступа: общедоступный

mako_available() {
	"$1" -c 'import markupsafe; from importlib.metadata import version; assert tuple(map(int, version("Mako").split(".")[:3])) >= (0, 8, 0)' 2>/dev/null
}

if ! mako_available python3; then
	host_venv="$BUILD_ROOT/host-venv"
	if [[ ! -x $host_venv/bin/python ]]; then
		python3 -m venv "$host_venv"
	fi
	if ! mako_available "$host_venv/bin/python"; then
		"$host_venv/bin/python" -m pip install --disable-pip-version-check \
			'Mako==1.3.10' 'MarkupSafe==3.0.4'
	fi
	host_site=$("$host_venv/bin/python" -c 'import sysconfig; print(sysconfig.get_path("purelib"))')
	export PYTHONPATH="$host_site${PYTHONPATH:+:$PYTHONPATH}"
fi

fetch "$(jq -r .source "$spec")" "$(jq -r .sha256 "$spec")" "$work/mesa.tar.xz"
source="$work/mesa-24.3.4"

if [[ ! -d $source ]]; then
	bsdtar -xf "$work/mesa.tar.xz" -C "$work"
fi

if ! grep -q SYNAPSE_LLVMPIPE_WORKER "$source/src/gallium/drivers/llvmpipe/lp_rast.c"; then
	patch --batch --fuzz=0 -d "$source" -p1 -i "$port/patches/synapse-worker-metrics.patch"
fi

if ! grep -q 'errno == ENOSYS' "$source/src/util/anon_file.c"; then
	patch --batch --fuzz=0 -d "$source" -p1 -i "$port/patches/synapse-memfd-fallback.patch"
fi

mkdir -p "$work/llvm/root" "$work/linux-headers" "$work/cxx-headers" "$work/wayland-sdk"

while IFS=$'\t' read -r filename url sha; do
	fetch "$url" "$sha" "$work/wayland-sdk/downloads/$filename"
	bsdtar --options=read_concatenated_archives -xf "$work/wayland-sdk/downloads/$filename" \
		-C "$work/wayland-sdk" --include 'usr/*'
done < <(jq -r '.[] | select(.name == "wayland-dev" or .name == "wayland-libs-client" or
    .name == "wayland-libs-server" or .name == "wayland-libs-egl" or
    .name == "wayland-protocols" or .name == "libdrm" or .name == "libdrm-dev" or
    .name == "eudev-libs" or .name == "eudev-dev" or
    .name == "libffi" or .name == "libffi-dev" or .name == "libbsd" or .name == "libmd" or
    .name == "libexpat" or .name == "libxml2" or .name == "xz-libs" or .name == "zlib" or
    .name == "libx11" or .name == "libx11-dev" or .name == "libxau" or .name == "libxau-dev" or
    .name == "libxcb" or .name == "libxcb-dev" or .name == "libxdmcp" or .name == "libxdmcp-dev" or
    .name == "libxext" or .name == "libxext-dev" or
    .name == "libxrender" or .name == "libxrender-dev" or
    .name == "xcb-proto" or .name == "xorgproto") |
    [.filename,.url,.sha256] | @tsv' "$ROOT/pkgs/weston/dependencies.json")

# Внутренние шейдеры Iris компилируются через libclc и SPIR-V из ветки LLVM 19
for package in libclc libclc-dev spirv-llvm-translator spirv-llvm-translator-dev spirv-llvm-translator-libs \
	spirv-tools spirv-tools-dev clang19-dev clang19-libs clang19-headers; do
	case "$package" in
		libclc|libclc-dev|clang19*) version=19.1.4-r0 ;;
		spirv-llvm-translator*) version=19.1.2-r0 ;;
		spirv-tools*) version=1.3.296.0-r0 ;;
	esac
	case "$package" in
		libclc) sha=92028a70cb3bb1ffe3bff4e610f83dad095a1e7dcc77733683a305a47e2093b1 ;;
		libclc-dev) sha=8f39bb63840744a774f45b71039aa47ee83f1d937ab44cb6141c621344a6b998 ;;
		spirv-llvm-translator) sha=94563802e6b798183a27b3f0770815d9a38ac9117b126f0549cd9c9a3606bed9 ;;
		spirv-llvm-translator-dev) sha=e8edffdcfb60b627c6c297645909c7e0d2ffabc8be9e8afb6c45500a7d3ca4ce ;;
		spirv-llvm-translator-libs) sha=6a4dfa8609debbed46a70e92a9938c94420c74549b0c63d96472bd6503e09a70 ;;
		spirv-tools) sha=706d79737c19e0c4e3be990f49044f515d1d4dd7a5cf5048ed8ba79eedfb39b6 ;;
		spirv-tools-dev) sha=1a4d6a4bac193902fc4e621ccfefb28b6331f5a2a8de77f2cc34c02319ca566b ;;
		clang19-dev) sha=b8e567d8f4bb62894375c03050aac791c96c826d873e86e47d31bca7ff6460a9 ;;
		clang19-libs) sha=946d59e7476d738921e6cb32806cfbf7043a405d324e665a6c2902221fe67193 ;;
		clang19-headers) sha=6686a5ced76e53e4a6ac150833b2590545a884122c86c3abe2c3a7ed529b514b ;;
	esac
	archive="$work/wayland-sdk/downloads/$package-$version.apk"
	fetch "https://dl-cdn.alpinelinux.org/alpine/v3.21/main/x86_64/$package-$version.apk" \
		"$sha" "$archive"
	destination="$work/wayland-sdk"
	case "$package" in
		clang19*) destination="$work/llvm/root" ;;
	esac
	bsdtar --options=read_concatenated_archives -xf "$archive" -C "$destination" --include 'usr/*'
done

while IFS=$'\t' read -r filename url sha; do
	fetch "$url" "$sha" "$work/wayland-sdk/downloads/$filename"
	bsdtar --options=read_concatenated_archives -xf "$work/wayland-sdk/downloads/$filename" \
		-C "$work/wayland-sdk" --include 'usr/*'
done < <(jq -r '.x11_assets[] | [.name,.url,.sha256] | @tsv' "$spec")

scanner="$work/wayland-sdk/usr/bin/wayland-scanner"
mv -f "$scanner" "$scanner.real"
cat >"$scanner" <<SCANNER
#!/bin/sh
# wayland-scanner: Запуск сборочного сканера с библиотеками musl
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: synapse-x86_64-v1
# Подсистема: сборка Mesa
# Первое изменение: 23.10.2026, последнее изменение: 23.10.2026
# Статус доступа: общедоступный
LD_LIBRARY_PATH='$work/wayland-sdk/usr/lib' exec '$scanner.real' "\$@"
SCANNER
chmod 755 "$scanner"

alias_path="$work/sysroot"
if [[ ! -e $alias_path ]]; then
	ln -s "$work/wayland-sdk" "$alias_path"
fi
[[ $(realpath "$alias_path") == $(realpath "$work/wayland-sdk") ]]
# pkg-config не должен возвращать Meson путь с кириллицей, alias обязан переживать перезапуски
sysroot_link="$alias_path"
if [[ $alias_path == *[!a-zA-Z0-9_./+-]* ]]; then
	suffix=$(printf '%s' "$alias_path" | sha256sum | cut -c1-24)
	sysroot_link="/tmp/synapse-sysroot-$UID-$suffix"
	if [[ ! -L $sysroot_link ]]; then
		ln -sT "$(realpath "$alias_path")" "$sysroot_link"
	fi
	[[ -L $sysroot_link && $(realpath "$sysroot_link") == $(realpath "$alias_path") ]]
fi
export PKG_CONFIG_SYSROOT_DIR="$sysroot_link"
export PKG_CONFIG_LIBDIR="$sysroot_link/usr/lib/pkgconfig:$sysroot_link/usr/share/pkgconfig"

while IFS=$'\t' read -r url sha; do
	archive="$work/llvm/downloads/${url##*/}"
	fetch "$url" "$sha" "$archive"
	bsdtar --options=read_concatenated_archives -xf "$archive" \
		-C "$work/llvm/root" --include 'usr/*'
done < <(jq -r '.llvm_assets[] | [.url,.sha256] | @tsv' "$spec")

fetch 'https://dl-cdn.alpinelinux.org/alpine/v3.22/main/x86_64/linux-headers-6.14.2-r0.apk' \
	b0d7184f0e8d926961b82dff3d8a6a1f85db100dfc97e3fa1e6a25bbe9fd0f71 "$work/linux-headers.apk"
bsdtar --options=read_concatenated_archives -xf "$work/linux-headers.apk" -C "$work/linux-headers" --include 'usr/*'
fetch 'https://dl-cdn.alpinelinux.org/alpine/v3.22/main/x86_64/libstdc++-dev-14.2.0-r6.apk' \
	13e2169b46a24f03c87caf91387312724b01951c222bd061d6d87c48903836a9 "$work/cxx-headers.apk"
bsdtar --options=read_concatenated_archives -xf "$work/cxx-headers.apk" -C "$work/cxx-headers" --include 'usr/*'
cp "$ROOT/build/cxx-shared.sh" "$work/cxx"
chmod 755 "$work/cxx"
cat >"$work/llvm-config" <<LLVM
#!/bin/sh
exec env LD_LIBRARY_PATH='$BUILD_ROOT/openjdk/payload/usr/lib/jvm/java-21-openjdk/lib:$work/llvm/root/usr/lib' \\
    '$work/llvm/root/usr/lib/llvm19/bin/llvm-config' "\$@"
LLVM
chmod 755 "$work/llvm-config"
cat >"$work/cross.ini.new" <<CROSS
[binaries]
c = ['env', 'SYNAPSE_LINK_MODE=dynamic', '$CC']
cpp = ['env', 'SYNAPSE_LINK_MODE=dynamic', '$work/cxx']
ar = 'ar'
strip = 'strip'
llvm-config = '$work/llvm-config'
pkg-config = 'pkg-config'
[host_machine]
system = 'linux'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'
[properties]
needs_exe_wrapper = false
CROSS
if ! cmp -s "$work/cross.ini.new" "$work/cross.ini"; then
	mv "$work/cross.ini.new" "$work/cross.ini"
else
	rm "$work/cross.ini.new"
fi

# Build-time компиляторы шейдеров запускаются на этом же x86_64 хосте
host_rpath="$work/wayland-sdk/usr/lib:"
host_rpath+="$work/llvm/root/usr/lib:"
host_rpath+="$BUILD_ROOT/openjdk/payload/usr/lib/jvm/java-21-openjdk/lib"
if ! grep -Fq "$host_rpath" "$source/src/compiler/clc/meson.build"; then
	patch --batch --fuzz=0 -d "$source" -p1 <<PATCH
--- a/src/compiler/clc/meson.build
+++ b/src/compiler/clc/meson.build
@@ -125,1 +125,1 @@
-  link_args : [ld_args_build_id],
+  link_args : [ld_args_build_id, '-Wl,-rpath,$host_rpath'],
PATCH
fi
if ! grep -Fq "$host_rpath" "$source/src/intel/compiler/meson.build"; then
	patch --batch --fuzz=0 -d "$source" -p1 <<PATCH
--- a/src/intel/compiler/meson.build
+++ b/src/intel/compiler/meson.build
@@ -180,1 +180,1 @@
-    link_args : [ld_args_build_id],
+    link_args : [ld_args_build_id, '-Wl,-rpath,$host_rpath'],
PATCH
fi

export LLVM_CONFIG="$work/llvm-config"
c_args="-D_GNU_SOURCE -isystem $(gcc -print-file-name=include)"
c_args+=" -idirafter $work/linux-headers/usr/include"
options=(-Dbuildtype=release -Dplatforms=x11,wayland
	-Dgallium-drivers=softpipe,llvmpipe,virgl,iris -Dvulkan-drivers=virtio,swrast -Dglx=dri
	-Degl=enabled -Dgbm=enabled -Dosmesa=true -Dllvm=enabled -Dshared-llvm=enabled -Ddraw-use-llvm=true
	-Dshared-glapi=enabled -Dzlib=disabled -Dzstd=disabled -Dexpat=disabled -Dxmlconfig=disabled -Dvideo-codecs=
	-Dgallium-va=disabled -Dgallium-vdpau=disabled -Dgallium-nine=false -Dgles1=disabled -Dgles2=enabled
	-Dshader-cache=disabled -Dlibunwind=disabled -Dglvnd=disabled
	"-Dc_args=$c_args"
	"-Dcpp_args=-D_GNU_SOURCE -idirafter $work/linux-headers/usr/include")

if [[ -f $work/egl-build/build.ninja ]] &&
	{ ! grep -Fq "$work/cxx" "$work/egl-build/build.ninja" ||
	  grep -Fq '/tmp/synapse-public-mesa' "$work/egl-build/compile_commands.json" ||
	  grep -Fq '/proc/' "$work/egl-build/compile_commands.json"; }; then
	# Старый sysroot нельзя сохранять в закешированных dependency flags
	meson setup "$work/egl-build" "$source" --wipe --cross-file "$work/cross.ini" \
		--prefix=/usr --libdir=lib "${options[@]}"
elif [[ -f $work/egl-build/build.ninja ]]; then
	meson configure "$work/egl-build" "${options[@]}"
else
	meson setup "$work/egl-build" "$source" --cross-file "$work/cross.ini" --prefix=/usr --libdir=lib "${options[@]}"
fi

ninja -C "$work/egl-build" -j"$JOBS"
meson install -C "$work/egl-build" --destdir "$work/stage"

for file in libOSMesa.so.8 libglapi.so.0 libgallium-24.3.4.so libEGL.so.1 libGLESv2.so.2 \
	libgbm.so.1; do
	copy "$work/stage/usr/lib/$file" "usr/lib/$file"
done

for file in swrast_dri.so kms_swrast_dri.so virtio_gpu_dri.so iris_dri.so; do
	copy "$work/stage/usr/lib/dri/$file" "usr/lib/dri/$file"
done

copy "$work/stage/usr/lib/gbm/dri_gbm.so" usr/lib/gbm/dri_gbm.so

for driver in virtio lvp; do
	copy "$work/stage/usr/lib/libvulkan_$driver.so" "usr/lib/libvulkan_$driver.so"
	for manifest in "$work/stage/usr/share/vulkan/icd.d/${driver}_icd."*.json; do
		copy "$manifest" "usr/share/vulkan/icd.d/${manifest##*/}"
	done
done

for file in libX11.so.6 libxcb-glx.so.0 libxcb.so.1 libX11-xcb.so.1 libXext.so.6 \
	libXxf86vm.so.1 libxcb-shm.so.0 libxcb-dri3.so.0 libxcb-present.so.0 \
	libxcb-xfixes.so.0; do
	copy "$work/wayland-sdk/usr/lib/$file" "usr/lib/$file"
done

for file in libdrm.so.2 libudev.so.1 libwayland-server.so.0 libwayland-egl.so.1; do
	copy "$work/wayland-sdk/usr/lib/$file" "usr/lib/$file"
done

for file in libgcc_s.so.1 libstdc++.so.6; do
	copy "$BUILD_ROOT/openjdk/payload/usr/lib/jvm/java-21-openjdk/lib/$file" "usr/lib/$file"
done

for file in libLLVM.so.19.1 libffi.so.8 libzstd.so.1 libxml2.so.2 liblzma.so.5; do
	copy "$work/llvm/root/usr/lib/$file" "usr/lib/$file"
done

copy "$source/docs/license.rst" usr/share/licenses/mesa/license.rst
copy "$BUILD_ROOT/openjdk/payload/usr/lib/jvm/java-21-openjdk/lib/libz.so.1" usr/lib/libz.so.1

for file in osmesa.h gl.h glext.h; do
	copy "$source/include/GL/$file" "usr/include/GL/$file"
done

for directory in EGL GLES2 GLES3 KHR; do
	mkdir -p "$payload/usr/include/$directory"
	cp -rL "$work/stage/usr/include/$directory/." "$payload/usr/include/$directory/"
done

copy "$SDK/docs/user/opengl.md" usr/share/doc/mesa/README.md

runtime_deps usr/lib "$work/wayland-sdk/usr/lib" "$work/llvm/root/usr/lib" \
	"$BUILD_ROOT/openjdk/payload/usr/lib/jvm/java-21-openjdk/lib"
rm -f "$payload/usr/lib/libwayland-client.so.0"
