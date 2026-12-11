# Vulkan Loader and Vulkan Headers use Apache-2.0 with the notices in their source archives.
prepare
fetch "$(jq -er .headers "$spec")" "$(jq -er .headers_sha256 "$spec")" "$work/headers.tar.gz"
mkdir -p "$work/headers"
bsdtar -xf "$work/headers.tar.gz" --strip-components 1 -C "$work/headers"
cmake -S "$work/headers" -B "$work/headers-build" -G Ninja \
    -DCMAKE_INSTALL_PREFIX="$work/headers-prefix" -DVULKAN_HEADERS_ENABLE_TESTS=OFF
cmake --install "$work/headers-build"

export SYNAPSE_LINK_MODE=dynamic
cmake -S "$source" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER="$CC" -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
    -DVulkanHeaders_DIR="$work/headers-prefix/share/cmake/VulkanHeaders" \
    -DBUILD_TESTS=OFF -DBUILD_WSI_WAYLAND_SUPPORT=ON -DBUILD_WSI_XLIB_SUPPORT=OFF \
    -DBUILD_WSI_XCB_SUPPORT=OFF
cmake --build "$work/build" -j "$JOBS"
copy "$work/build/loader/libvulkan.so.1" usr/lib/libvulkan.so.1
copy "$source/LICENSE.txt" usr/share/licenses/vulkan-loader/loader-LICENSE.txt
copy "$work/headers/LICENSE.md" usr/share/licenses/vulkan-loader/headers-LICENSE.md
mkdir -p "$payload/usr/share/licenses/vulkan-loader/headers"
cp "$work/headers/LICENSES/"* "$payload/usr/share/licenses/vulkan-loader/headers/"
