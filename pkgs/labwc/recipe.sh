# recipe.sh: Собрать Labwc и wlroots для вложенного Wayland-сеанса
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: synapse-x86_64-v1
# Описание: Использовать системный Wayland SDK и закрытые библиотеки пакета
# Подсистема: сборка пакетов
# Первое изменение: 28.10.2026
# Последнее изменение: 16.12.2026
# Доступ: общедоступный

prepare

xwayland_url=$(jq -er .xwayland_source "$spec")
xwayland_archive=${xwayland_url##*/}

fetch "$(jq -er .wlroots_source "$spec")" "$(jq -er .wlroots_sha256 "$spec")" \
	"$work/wlroots.tar.gz"
fetch "$(jq -er .swaybg_source "$spec")" "$(jq -er .swaybg_sha256 "$spec")" \
	"$work/swaybg.tar.gz"
fetch "$(jq -er .themes_source "$spec")" "$(jq -er .themes_sha256 "$spec")" \
	"$work/openbox-themes.tar.gz"
fetch "$xwayland_url" "$(jq -er .xwayland_sha256 "$spec")" "$work/$xwayland_archive"

wlroots="$work/wlroots-0.19.3"
if [[ ! -d $wlroots ]]; then
	bsdtar -xf "$work/wlroots.tar.gz" -C "$work"
fi

if ! grep -q synapse_renderer "$wlroots/include/wlr/render/wlr_renderer.h"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 -i "$port/patches/synapse-render-info.patch"
fi

cp "$port/synapse-headless.inc" "$wlroots/backend/headless/"
if ! grep -q synapse-headless.inc "$wlroots/backend/headless/output.c"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 -i "$port/patches/synapse-framebuffer.patch"
fi

if grep -q 'synapse_fb_fd >= 0 || !synapse_fb_open' "$wlroots/backend/headless/output.c"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 <<'PATCH'
--- a/backend/headless/output.c
+++ b/backend/headless/output.c
@@ -140,3 +140,7 @@
 	if (getenv("SYNAPSE_FB") != NULL) {
-		if (synapse_fb_fd >= 0 || !synapse_fb_open(&width, &height)) {
+		if (synapse_fb_fd >= 0) {
+			wlr_log(WLR_DEBUG, "SynapseOS framebuffer is already in use by this compositor");
+			return NULL;
+		}
+		if (!synapse_fb_open(&width, &height)) {
 			wlr_log(WLR_ERROR, "Cannot open SynapseOS framebuffer");
PATCH
fi

if grep -q 'synapse_fb_present(state)' "$wlroots/backend/headless/output.c"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 <<'PATCH'
--- a/backend/headless/output.c
+++ b/backend/headless/output.c
@@ -65,1 +65,1 @@
-			!synapse_fb_present(state)) {
+			!synapse_fb_present(wlr_output, state)) {
PATCH
fi

if ! sed -n '/^static bool output_set_cursor(/,/^static void output_destroy(/p' \
    "$wlroots/backend/headless/output.c" | grep -q 'synapse_fb_fd >= 0'; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 -i "$port/patches/synapse-software-cursor.patch"
fi

if ! grep -q 'synapse_fb_poll_mode, wlr_output' "$wlroots/backend/headless/output.c"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 -i "$port/patches/synapse-live-mode.patch"
fi

if ! grep -q 'wlr_output_state_set_transform(&state, synapse_panel_transform)' "$wlroots/backend/headless/output.c"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 <<'PATCH'
--- a/backend/headless/output.c
+++ b/backend/headless/output.c
@@ -163,1 +163,4 @@
-	wlr_output_state_set_custom_mode(&state, width, height, 0);
+	wlr_output_state_set_custom_mode(&state, width, height, 0);
+	if (synapse_fb_fd >= 0) {
+		wlr_output_state_set_transform(&state, synapse_panel_transform);
+	}
PATCH
fi

if ! grep -q 'synapse_kms_refresh(&synapse_kms.mode)' "$wlroots/backend/headless/output.c"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 <<'PATCH'
--- a/backend/headless/output.c
+++ b/backend/headless/output.c
@@ -163 +163,2 @@
-	wlr_output_state_set_custom_mode(&state, width, height, 0);
+	int32_t refresh = synapse_kms.fd >= 0 ? synapse_kms_refresh(&synapse_kms.mode) : 0;
+	wlr_output_state_set_custom_mode(&state, width, height, refresh);
@@ -171 +172 @@
-	output_update_refresh(output, 0);
+	output_update_refresh(output, refresh);
PATCH
fi

# Резервировать DRM lease только для основного узла, render node работает через GBM
if ! grep -q 'drmGetNodeTypeFromFd(drm_fd) == DRM_NODE_PRIMARY' \
	"$wlroots/render/allocator/allocator.c"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 <<'PATCH'
--- a/render/allocator/allocator.c
+++ b/render/allocator/allocator.c
@@ -37,1 +37,1 @@
-	if (drmIsMaster(drm_fd)) {
+	if (drmGetNodeTypeFromFd(drm_fd) == DRM_NODE_PRIMARY && drmIsMaster(drm_fd)) {
PATCH
fi

cp "$port/synapse-input.inc" "$wlroots/backend/headless/"
if ! grep -q synapse-input.inc "$wlroots/backend/headless/backend.c"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 -i "$port/patches/synapse-input.patch"
fi

[[ -d $BUILD_ROOT/weston/sdk/usr/lib/pkgconfig ]]
rm -rf "$work/sdk"
mkdir -p "$work/sdk"
cp -a "$BUILD_ROOT/weston/sdk/." "$work/sdk/"
cp -a "$BUILD_ROOT/mesa/wayland-sdk/usr/include/." "$work/sdk/usr/include/"
cp -a "$BUILD_ROOT/mesa/wayland-sdk/usr/lib/." "$work/sdk/usr/lib/"
cp -a "$BUILD_ROOT/mesa/stage/usr/include/GL/." "$work/sdk/usr/include/GL/"
cp "$BUILD_ROOT/mesa/stage/usr/include/gbm.h" "$work/sdk/usr/include/gbm.h"
cp -a "$BUILD_ROOT/mesa/stage/usr/lib/." "$work/sdk/usr/lib/"
cp -a "$BUILD_ROOT/mesa/llvm/root/usr/lib/libLLVM.so.19.1" "$work/sdk/usr/lib/"

while IFS=$'\t' read -r branch repository filename checksum; do
	archive="$work/xwayland-apks/$filename"
	fetch "https://dl-cdn.alpinelinux.org/alpine/$branch/$repository/x86_64/$filename" \
		"$checksum" "$archive"
	mkdir -p "$work/xwayland-apk-stage"
	bsdtar -xf "$archive" -C "$work/xwayland-apk-stage"
	cp -a "$work/xwayland-apk-stage/usr/." "$work/sdk/usr/"
	rm -rf "$work/xwayland-apk-stage"
done < <(jq -r '.[] | [.branch // "v3.22", .repo, .filename, .sha256] | @tsv' \
	"$port/xwayland-dependencies.json")

if grep -q 'snprintf(path, sizeof(s.sun_path)' "$work/sdk/usr/include/X11/Xtrans/Xtranssock.c"; then
	patch --batch --fuzz=0 -d "$work/sdk" -p1 -i "$port/patches/xtrans-safe-socket-path.patch"
fi

alias_path="$work/sysroot"
if [[ ! -e $alias_path ]]; then
	ln -s "$work/sdk" "$alias_path"
fi

[[ $(realpath "$alias_path") == $(realpath "$work/sdk") ]]
export PKG_CONFIG_SYSROOT_DIR="$alias_path"
export PKG_CONFIG_LIBDIR="$alias_path/usr/lib/pkgconfig:$alias_path/usr/share/pkgconfig"

cat >"$work/cross.ini" <<CROSS
[binaries]
c = ['env', 'SYNAPSE_LINK_MODE=dynamic', '$CC']
ar = 'ar'
strip = 'strip'
pkg-config = 'pkg-config'
[host_machine]
system = 'linux'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'
[properties]
needs_exe_wrapper = true
[built-in options]
c_args = ['-D_GNU_SOURCE', '-isystem', '$(gcc -print-file-name=include)',
    '-I$SDK/include', '-I$SDK/apps/apps/nano-x/upstream/src/drivers',
    '-idirafter', '$BUILD_ROOT/mesa/linux-headers/usr/include']
c_link_args = ['-L$alias_path/usr/lib', '-Wl,-rpath-link,$alias_path/usr/lib']
CROSS

# Пробный GLX-клиент закрывается сразу. Сохранить Xwayland и его сокеты до выхода из Labwc.
if grep -Fq 'argv[i++] = "-terminate";' "$wlroots/xwayland/server.c"; then
	patch --batch --fuzz=0 -d "$wlroots" -p1 <<'PATCH'
--- a/xwayland/server.c
+++ b/xwayland/server.c
@@ -52,9 +52 @@
-	argv[i++] = "-terminate";
-#if HAVE_XWAYLAND_TERMINATE_DELAY
-	char terminate_delay[16];
-	if (server->options.terminate_delay > 0) {
-		snprintf(terminate_delay, sizeof(terminate_delay), "%d",
-			server->options.terminate_delay);
-		argv[i++] = terminate_delay;
-	}
-#endif
+	argv[i++] = "-noreset";
PATCH
fi

meson setup "$work/wlroots-build" "$wlroots" --wipe --cross-file "$work/cross.ini" \
	--prefix=/usr --libdir=lib --buildtype=release '-Dbackends=[]' \
	'-Drenderers=gles2' '-Dallocators=gbm' -Dsession=disabled -Dxwayland=enabled \
	-Dexamples=false -Dauto_features=disabled -Dwerror=true

ninja -C "$work/wlroots-build" -j"$JOBS"
meson install -C "$work/wlroots-build" --destdir "$work/wlroots-stage"
cp -a "$work/wlroots-stage/usr/include/." "$work/sdk/usr/include/"
cp -a "$work/wlroots-stage/usr/lib/." "$work/sdk/usr/lib/"

labwc_link_args="-L$alias_path/usr/lib -Wl,-rpath-link,$alias_path/usr/lib"
labwc_link_args+=" -Wl,--no-as-needed $alias_path/usr/lib/libLLVM.so.19.1"

if ! grep -q 'keep_client_resize_visible' "$source/src/xdg.c"; then
	patch --batch --fuzz=0 -d "$source" -p1 -i "$port/patches/xdg-keep-client-resize-visible.patch"
fi

if ! grep -q 'wlr_scene_node_set_enabled(&view->scene_tree->node, false);' "$source/src/xwayland.c"; then
	patch --batch --fuzz=0 -d "$source" -p1 <<'PATCH'
--- a/src/xwayland.c
+++ b/src/xwayland.c
@@ -883,0 +884,3 @@
+	// Буфер XWayland мог появиться до map, повторное включение создаёт damage
+	wlr_scene_node_set_enabled(&view->scene_tree->node, false);
+	wlr_scene_node_set_enabled(&view->scene_tree->node, true);
PATCH
fi

if ! grep -q 'synapse-layout.sock' "$source/src/server.c"; then
	patch --batch --fuzz=0 -d "$source" -p1 <<'PATCH'
--- a/src/server.c	2026-12-14 16:19:28.384152225 +0300
+++ b/src/server.c	2026-12-14 17:12:57.832815008 +0300
@@ -4,6 +4,14 @@
 #include <signal.h>
 #include <string.h>
 #include <sys/wait.h>
+#include <errno.h>
+#include <fcntl.h>
+#include <stdlib.h>
+#include <sys/socket.h>
+#include <sys/un.h>
+#include <unistd.h>
+#include <wlr/types/wlr_keyboard.h>
+#include <wlr/types/wlr_keyboard_group.h>
 #include <wlr/backend/headless.h>
 #include <wlr/backend/multi.h>
 #include <wlr/render/allocator.h>
@@ -142,6 +150,210 @@
 	return 0;
 }
 
+// Сокет состояния раскладки для synapse-panel: 'g' читает группу, 'n' переключает
+struct layout_client {
+	int fd;
+	struct server *server;
+	struct wl_event_source *source;
+};
+
+static int layout_socket = -1;
+static struct wl_event_source *layout_accept_source;
+
+static void
+layout_client_destroy(struct layout_client *client)
+{
+	if (client->source != NULL) {
+		wl_event_source_remove(client->source);
+	}
+	if (client->fd >= 0) {
+		close(client->fd);
+	}
+	free(client);
+}
+
+// Ответить панели текущей группой и числом раскладок
+static void
+layout_client_respond(struct layout_client *client, char command)
+{
+	struct server *server = client->server;
+	struct wlr_keyboard_group *group = server->seat.keyboard_group;
+	uint32_t layouts = 1;
+	xkb_layout_index_t current = 0;
+
+	if (group != NULL && group->keyboard.keymap != NULL) {
+		layouts = xkb_keymap_num_layouts(group->keyboard.keymap);
+		if (layouts == 0) {
+			layouts = 1;
+		}
+		current = group->keyboard.modifiers.group;
+	}
+
+	if (command == 'n' && layouts > 1 && group != NULL) {
+		keyboard_update_layout(&server->seat, (current + 1) % layouts);
+		current = group->keyboard.modifiers.group;
+	}
+
+	char reply[32];
+	int length = snprintf(reply, sizeof(reply), "%u %u\n",
+		(unsigned)current, layouts);
+	if (length > 0) {
+		ssize_t written = write(client->fd, reply, (size_t)length);
+		(void)written;
+	}
+
+	layout_client_destroy(client);
+}
+
+// Прочитать команду панели и ответить на неё
+static int
+handle_layout_client(int fd, uint32_t mask, void *data)
+{
+	struct layout_client *client = data;
+	(void)fd;
+	(void)mask;
+
+	char command[8];
+	ssize_t count = read(client->fd, command, sizeof(command));
+	if (count < 0) {
+		if (errno == EAGAIN || errno == EINTR) {
+			return 0;
+		}
+		layout_client_destroy(client);
+		return 0;
+	}
+	if (count == 0) {
+		layout_client_destroy(client);
+		return 0;
+	}
+
+	for (ssize_t index = 0; index < count; index++) {
+		if (command[index] == 'g' || command[index] == 'n') {
+			layout_client_respond(client, command[index]);
+			return 0;
+		}
+	}
+	return 0;
+}
+
+// Принять подключение панели к сокету раскладки
+static int
+handle_layout_accept(int fd, uint32_t mask, void *data)
+{
+	struct server *server = data;
+	(void)fd;
+	(void)mask;
+
+	for (;;) {
+		int conn = accept(fd, NULL, NULL);
+		if (conn < 0) {
+			break;
+		}
+
+		int flags = fcntl(conn, F_GETFL, 0);
+		if (flags < 0 || fcntl(conn, F_SETFL, flags | O_NONBLOCK) != 0 ||
+				fcntl(conn, F_SETFD, FD_CLOEXEC) != 0) {
+			close(conn);
+			continue;
+		}
+
+		struct layout_client *client = calloc(1, sizeof(*client));
+		if (client == NULL) {
+			close(conn);
+			break;
+		}
+		client->fd = conn;
+		client->server = server;
+		client->source = wl_event_loop_add_fd(server->wl_event_loop,
+			conn, WL_EVENT_READABLE, handle_layout_client, client);
+		if (client->source == NULL) {
+			layout_client_destroy(client);
+		}
+	}
+	return 0;
+}
+
+// Открыть сокет раскладки в каталоге сеанса пользователя
+static void
+layout_socket_listen(struct server *server)
+{
+	const char *runtime = getenv("XDG_RUNTIME_DIR");
+	union {
+		struct sockaddr_un unix;
+		struct sockaddr generic;
+	} address = {.unix = {.sun_family = AF_UNIX}};
+	size_t runtime_length = runtime == NULL ? 0 : strlen(runtime);
+
+	if (runtime == NULL ||
+			runtime_length + sizeof("/synapse-layout.sock") - 1 >=
+			sizeof(address.unix.sun_path)) {
+		return;
+	}
+
+	memcpy(address.unix.sun_path, runtime, runtime_length);
+	memcpy(address.unix.sun_path + runtime_length, "/synapse-layout.sock",
+		sizeof("/synapse-layout.sock"));
+
+	layout_socket = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
+	if (layout_socket < 0) {
+		return;
+	}
+
+	int flags = fcntl(layout_socket, F_GETFL, 0);
+	if (flags < 0 || fcntl(layout_socket, F_SETFL, flags | O_NONBLOCK) != 0) {
+		close(layout_socket);
+		layout_socket = -1;
+		return;
+	}
+
+	unlink(address.unix.sun_path);
+	if (bind(layout_socket, &address.generic, sizeof(address.unix)) != 0 ||
+			chmod(address.unix.sun_path, 0600) != 0 ||
+			listen(layout_socket, 4) != 0) {
+		close(layout_socket);
+		layout_socket = -1;
+		unlink(address.unix.sun_path);
+		return;
+	}
+
+	layout_accept_source = wl_event_loop_add_fd(server->wl_event_loop,
+		layout_socket, WL_EVENT_READABLE, handle_layout_accept, server);
+	if (layout_accept_source == NULL) {
+		close(layout_socket);
+		layout_socket = -1;
+		unlink(address.unix.sun_path);
+	}
+}
+
+// Закрыть сокет раскладки при завершении композитора
+static void
+layout_socket_finish(void)
+{
+	if (layout_accept_source != NULL) {
+		wl_event_source_remove(layout_accept_source);
+		layout_accept_source = NULL;
+	}
+	if (layout_socket >= 0) {
+		close(layout_socket);
+		layout_socket = -1;
+	}
+	const char *runtime = getenv("XDG_RUNTIME_DIR");
+	union {
+		struct sockaddr_un unix;
+		struct sockaddr generic;
+	} address = {.unix = {.sun_family = AF_UNIX}};
+	size_t runtime_length = runtime == NULL ? 0 : strlen(runtime);
+
+	if (runtime != NULL &&
+			runtime_length + sizeof("/synapse-layout.sock") - 1 <
+			sizeof(address.unix.sun_path)) {
+		memcpy(address.unix.sun_path, runtime, runtime_length);
+		memcpy(address.unix.sun_path + runtime_length, "/synapse-layout.sock",
+			sizeof("/synapse-layout.sock"));
+		unlink(address.unix.sun_path);
+	}
+}
+
 static int
 handle_sigterm(int signal, void *data)
 {
@@ -476,6 +688,7 @@
 		server->wl_event_loop, SIGTERM, handle_sigterm, server->wl_display);
 	server->sigchld_source = wl_event_loop_add_signal(
 		server->wl_event_loop, SIGCHLD, handle_sigchld, server);
+	layout_socket_listen(server);
 
 	/*
 	 * Prevent wayland clients that request the X11 clipboard but closing
@@ -808,6 +1021,7 @@
 	wl_event_source_remove(server->sigint_source);
 	wl_event_source_remove(server->sigterm_source);
 	wl_event_source_remove(server->sigchld_source);
+	layout_socket_finish();
 
 	wl_display_destroy_clients(server->wl_display);
 
PATCH
fi

cp "$port/render-status.h" "$source/src/synapse-render-status.h"
if ! grep -q publish_render_status "$source/src/server.c"; then
	patch --batch --fuzz=0 -d "$source" -p1 -i "$port/patches/synapse-active-renderer.patch"
fi

cp "$port/window-capture.inc" "$source/src/"
wayland-scanner server-header "$port/synapse-window-capture.xml" "$source/src/synapse-window-server.h"
wayland-scanner private-code "$port/synapse-window-capture.xml" "$source/src/synapse-window-wire.inc"

# Тестовый профиль использует проверенную панель, сохраняя личные файлы autostart.
if ! grep -Fq 'synapse_i915_test_autostart' "$source/src/config/session.c"; then
	patch --batch --fuzz=0 -d "$source" -p1 <<'PATCH'
--- a/src/config/session.c
+++ b/src/config/session.c
@@ -323,0 +324,18 @@
+static bool
+synapse_i915_test_autostart(void)
+{
+	FILE *cmdline = fopen("/proc/cmdline", "r");
+	if (!cmdline) {
+		return false;
+	}
+	char word[96];
+	bool test = false;
+	bool trial = false;
+	while (fscanf(cmdline, "%95s", word) == 1) {
+		test |= strcmp(word, "i915_pci_prepare") == 0;
+		trial |= strcmp(word, "nx_wifi_usb_pnp") == 0;
+	}
+	fclose(cmdline);
+	return test && trial;
+}
+
@@ -328,0 +347,5 @@
+	if (synapse_i915_test_autostart()) {
+		wlr_log(WLR_INFO, "run NX test system autostart");
+		spawn_async_no_shell("sh /etc/xdg/labwc/autostart");
+		return;
+	}
PATCH
fi

meson setup "$work/labwc-build" "$source" --wipe --cross-file "$work/cross.ini" \
	--prefix=/usr --libdir=lib --buildtype=release -Dxwayland=enabled \
	-Dicon=disabled -Dsvg=disabled -Dauto_features=disabled -Dwerror=true \
	"-Dc_link_args=$labwc_link_args"

ninja -C "$work/labwc-build" -j"$JOBS"
copy "$work/labwc-build/labwc" usr/libexec/labwc/labwc
copy "$work/labwc-build/clients/labnag" usr/libexec/labwc/labnag
copy "$work/sdk/usr/bin/xkbcomp" bin/xkbcomp
copy "$work/wlroots-stage/usr/lib/libwlroots-0.19.so" \
	usr/lib/labwc/runtime/libwlroots-0.19.so
"$CC" -O2 -Wall -Wextra -Werror -I"$work/sdk/usr/include/libdrm" \
    -idirafter "$BUILD_ROOT/mesa/linux-headers/usr/include" "$port/launch.c" -o "$work/labwc-launch"
copy "$work/labwc-launch" bin/labwc
copy "$source/LICENSE" usr/share/licenses/labwc/LICENSE
copy "$wlroots/LICENSE" usr/share/licenses/labwc/wlroots-LICENSE

xwayland="$work/${xwayland_archive%.tar.xz}"
if [[ ! -d $xwayland ]]; then
	bsdtar -xf "$work/$xwayland_archive" -C "$work"
fi

# Xwayland ищет программный DRI-драйвер по пути внутри гостевой системы
if grep -q "dri_dep.get_variable(pkgconfig : 'dridriverdir')" "$xwayland/include/meson.build"; then
	patch --batch --fuzz=0 -d "$xwayland" -p1 <<'PATCH'
--- a/include/meson.build
+++ b/include/meson.build
@@ -207,1 +207,1 @@
-    conf_data.set_quoted('DRI_DRIVER_PATH', dri_dep.get_variable(pkgconfig : 'dridriverdir'))
+    conf_data.set_quoted('DRI_DRIVER_PATH', '/usr/lib/dri')
PATCH
fi

build_xwayland() {
	local source_dir=$1 build_dir=$2
	meson setup "$build_dir" "$source_dir" --wipe --cross-file "$work/cross.ini" \
		--prefix=/usr --libdir=lib --bindir=/bin --buildtype=release -Dglamor=true -Dglx=true \
		-Ddri3=true -Ddrm=false -Dxvfb=false -Dxdmcp=false -Dsecure-rpc=false \
		-Dxwayland_ei=false -Dsha1=libmd -Doptimization=2 -Ddocs=false \
		-Ddevel-docs=false -Ddocs-pdf=false -Dauto_features=disabled -Dwerror=true \
		"-Dc_link_args=-L$alias_path/usr/lib -Wl,-rpath-link,$alias_path/usr/lib -Wl,--no-as-needed $alias_path/usr/lib/libLLVM.so.19.1"
	ninja -C "$build_dir" -j"$JOBS"
}

build_xwayland "$xwayland" "$work/xwayland-build"
copy "$work/xwayland-build/hw/xwayland/Xwayland" bin/Xwayland

# Отдельный сервер для Labwc с wl_shm и аппаратным DRI3
if [[ ${SYNAPSE_BUILD_XWAYLAND_I915:-0} == 1 ]]; then
	iris_src="$work/xwayland-i915-src"
	mkdir -p "$iris_src"
	bsdtar -xf "$work/$xwayland_archive" --strip-components 1 -C "$iris_src"
	cp "$xwayland/include/meson.build" "$iris_src/include/meson.build"
	patch --batch --fuzz=0 -d "$iris_src" -p1 <<'PATCH'
--- a/hw/xwayland/xwayland-screen.h
+++ b/hw/xwayland/xwayland-screen.h
@@ -104,0 +105 @@
+    Bool i915_shm;
--- a/hw/xwayland/xwayland-glamor.c
+++ b/hw/xwayland/xwayland-glamor.c
@@ -230 +230,5 @@
-    if (!xwl_glamor_has_wl_interfaces(xwl_screen)) {
+    const char *mode = getenv("SYNAPSE_XWL_I915_SHM");
+    if (mode && strcmp(mode, "1") == 0 && !xwl_screen->dmabuf &&
+        !xwl_glamor_has_wl_drm(xwl_screen) && xwl_screen->shm) {
+        xwl_screen->i915_shm = TRUE;
+    } else if (!xwl_glamor_has_wl_interfaces(xwl_screen)) {
@@ -259,0 +264,3 @@
+    if (xwl_screen->i915_shm) {
+        ErrorF("Xwayland: GLX provider registered\n");
+    }
--- a/hw/xwayland/xwayland-shm.h
+++ b/hw/xwayland/xwayland-shm.h
@@ -34,0 +35,3 @@
+Bool xwl_readback_init(void);
+void xwl_readback_destroy(PixmapPtr pixmap);
+struct wl_buffer *xwl_shm_readback(PixmapPtr pixmap);
--- a/hw/xwayland/xwayland-pixmap.c
+++ b/hw/xwayland/xwayland-pixmap.c
@@ -67,0 +68,4 @@
+    if (!pixmap || !pixmap->drawable.pScreen) {
+        return NULL;
+    }
+
@@ -133,0 +138,4 @@
+    if (!xwl_readback_init()) {
+        return FALSE;
+    }
+
--- a/hw/xwayland/xwayland-shm.c
+++ b/hw/xwayland/xwayland-shm.c
@@ -243,0 +244,104 @@
+// У копии для композитора отдельный ключ, исходный буфер принадлежит GBM
+static DevPrivateKeyRec readback_key;
+
+// Зарегистрировать ключ до создания первого изображения
+Bool
+xwl_readback_init(void)
+{
+    return dixRegisterPrivateKey(&readback_key, PRIVATE_PIXMAP, 0);
+}
+
+// Удалить копию после последней ссылки на исходное изображение
+void
+xwl_readback_destroy(PixmapPtr pixmap)
+{
+    struct xwl_pixmap *copy = dixLookupPrivate(&pixmap->devPrivates, &readback_key);
+    if (!copy) {
+        return;
+    }
+
+    dixSetPrivate(&pixmap->devPrivates, &readback_key, NULL);
+    xwl_pixmap_del_buffer_release_cb(pixmap);
+    wl_buffer_destroy(copy->buffer);
+    munmap(copy->data, copy->size);
+    free(copy);
+}
+
+// Создать буфер Wayland только после успешного выделения общей памяти
+static struct xwl_pixmap *
+readback_create(PixmapPtr pixmap, struct wl_shm *shm, int stride, int size)
+{
+    struct xwl_pixmap *copy = calloc(1, sizeof(*copy));
+    if (!copy) {
+        return NULL;
+    }
+
+    int fd = os_create_anonymous_file(size);
+    if (fd < 0) {
+        free(copy);
+        return NULL;
+    }
+
+    copy->size = size;
+    copy->data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
+    if (copy->data == MAP_FAILED || !copy->data) {
+        if (copy->data != MAP_FAILED) {
+            munmap(copy->data, size);
+        }
+        close(fd);
+        free(copy);
+        return NULL;
+    }
+
+    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
+    close(fd);
+    if (pool) {
+        DrawablePtr d = &pixmap->drawable;
+        copy->buffer = wl_shm_pool_create_buffer(pool, 0, d->width, d->height,
+                                                 stride, shm_format_for_depth(d->depth));
+        wl_shm_pool_destroy(pool);
+    }
+
+    if (!copy->buffer || wl_buffer_add_listener(copy->buffer, &xwl_shm_buffer_listener, pixmap) < 0) {
+        if (copy->buffer) {
+            wl_buffer_destroy(copy->buffer);
+        }
+        munmap(copy->data, size);
+        free(copy);
+        return NULL;
+    }
+
+    dixSetPrivate(&pixmap->devPrivates, &readback_key, copy);
+    return copy;
+}
+
+// Скопировать завершённый кадр Iris в буфер композитора без DMA-BUF
+struct wl_buffer *
+xwl_shm_readback(PixmapPtr pixmap)
+{
+    DrawablePtr d = &pixmap->drawable;
+    ScreenPtr screen = d->pScreen;
+    struct xwl_screen *xwl = xwl_screen_get(screen);
+    if (!xwl || !xwl->shm || !screen->GetImage || !d->width || !d->height ||
+        d->bitsPerPixel != 32 || (d->depth != 24 && d->depth != 32)) {
+        return NULL;
+    }
+
+    int stride = PixmapBytePad(d->width, d->depth);
+    if (stride != 4 * (int)d->width || d->height > INT32_MAX / stride) {
+        return NULL;
+    }
+
+    int size = stride * d->height;
+    struct xwl_pixmap *copy = dixLookupPrivate(&pixmap->devPrivates, &readback_key);
+    if (!copy) {
+        copy = readback_create(pixmap, xwl->shm, stride, size);
+    }
+    if (!copy || copy->size != (size_t)size) {
+        return NULL;
+    }
+
+    screen->GetImage(d, 0, 0, d->width, d->height, ZPixmap, ~0UL, copy->data);
+    return copy->buffer;
+}
+
--- a/hw/xwayland/xwayland-glamor-gbm.c
+++ b/hw/xwayland/xwayland-glamor-gbm.c
@@ -60,0 +61 @@
+#include "xwayland-shm.h"
@@ -321,0 +323,9 @@
+    // Для показа через wl_shm не нужен экспорт буфера окна в DMA-BUF
+    if (xwl_screen->i915_shm && hint != CREATE_PIXMAP_USAGE_SHARED) {
+        pixmap = glamor_create_pixmap(xwl_screen->screen, width, height, depth, hint);
+        if (pixmap && xwl_screen->rootless && hint == CREATE_PIXMAP_USAGE_BACKING_PIXMAP) {
+            glamor_clear_pixmap(pixmap);
+        }
+        return pixmap;
+    }
+
@@ -437,0 +448,4 @@
+    if (xwl_screen->i915_shm && pixmap->refcnt == 1) {
+        xwl_readback_destroy(pixmap);
+    }
+
@@ -541,0 +556,4 @@
+
+    if (xwl_screen->i915_shm) {
+        return xwl_shm_readback(pixmap);
+    }
@@ -627,3 +645,3 @@
-    drmFreeDevice(&xwl_gbm->device);
-    if (xwl_gbm->drm_fd)
-        close(xwl_gbm->drm_fd);
+    if (xwl_gbm->device) {
+        drmFreeDevice(&xwl_gbm->device);
+    }
@@ -633,0 +652,3 @@
+    if (xwl_gbm->drm_fd >= 0) {
+        close(xwl_gbm->drm_fd);
+    }
@@ -1659 +1680,21 @@
-    if (!xwl_gbm->drm && !xwl_glamor_gbm_init_main_dev(xwl_screen))
+    if (xwl_screen->i915_shm) {
+        xwl_gbm->device_name = strdup("/dev/dri/renderD128");
+        if (!xwl_gbm->device_name) {
+            goto error;
+        }
+        xwl_gbm->drm_fd = open(xwl_gbm->device_name, O_RDWR | O_CLOEXEC);
+        if (xwl_gbm->drm_fd < 0) {
+            ErrorF("Xwayland: i915 render node unavailable\n");
+            goto error;
+        }
+
+        drmVersionPtr version = drmGetVersion(xwl_gbm->drm_fd);
+        if (version) {
+            xwl_gbm->fd_render_node = version->name && strcmp(version->name, "i915") == 0;
+            drmFreeVersion(version);
+        }
+        if (!xwl_gbm->fd_render_node) {
+            ErrorF("Xwayland: expected i915 render node\n");
+            goto error;
+        }
+    } else if (!xwl_gbm->drm && !xwl_glamor_gbm_init_main_dev(xwl_screen))
@@ -1694,0 +1736,7 @@
+    }
+    if (xwl_screen->i915_shm) {
+        if (!strstr((const char *)renderer, "Intel")) {
+            ErrorF("Xwayland: unexpected renderer %s\n", renderer);
+            goto error;
+        }
+        ErrorF("Xwayland: i915 EGL renderer=%s\n", renderer);
@@ -1762,0 +1811,6 @@
+    if (xwl_screen->i915_shm) {
+        // У композитора нет списка модификаторов и основного устройства DMA-BUF
+        xwl_dri3_info.get_formats = NULL;
+        xwl_dri3_info.get_modifiers = NULL;
+        xwl_dri3_info.get_drawable_modifiers = NULL;
+    }
@@ -1785,0 +1840,3 @@
+    if (xwl_screen->i915_shm) {
+        ErrorF("Xwayland: DRI3 via i915, wl_shm output\n");
+    }
@@ -1816,0 +1874 @@
+    xwl_gbm->drm_fd = -1;
--- a/hw/xwayland/xwayland-present.c
+++ b/hw/xwayland/xwayland-present.c
@@ -771,0 +772,4 @@
+    if (xwl_window->xwl_screen->i915_shm) {
+        return FALSE;
+    }
+
--- a/hw/xwayland/xwayland-screen.c
+++ b/hw/xwayland/xwayland-screen.c
@@ -1111,0 +1112,4 @@
+       if (xwl_screen->i915_shm) {
+           ErrorF("Xwayland: i915 initialization failed\n");
+           return FALSE;
+       }
--- a/glamor/glamor_glx_provider.c
+++ b/glamor/glamor_glx_provider.c
@@ -345 +345,4 @@
-    eglGetConfigs(screen->display, NULL, 0, &nconfigs);
+    if (!eglGetConfigs(screen->display, NULL, 0, &nconfigs) || nconfigs <= 0) {
+        ErrorF("Xwayland: no EGL configurations for GLX\n");
+        return NULL;
+    }
@@ -349 +352,6 @@
-    eglGetConfigs(screen->display, host_configs, nconfigs, &nconfigs);
+    int capacity = nconfigs;
+    if (!eglGetConfigs(screen->display, host_configs, capacity, &nconfigs) ||
+        nconfigs <= 0 || nconfigs > capacity) {
+        free(host_configs);
+        return NULL;
+    }
@@ -416,0 +425 @@
+        free(screen->configs);
@@ -428,0 +438 @@
+    ErrorF("Xwayland: GLX screen initialized\n");
--- a/os/osinit.c
+++ b/os/osinit.c
@@ -57,0 +58,2 @@
+#include <ucontext.h>
+extern const char __ehdr_start[];
@@ -134,0 +137,8 @@
+#if defined(SA_SIGINFO) && defined(REG_RIP) && defined(__x86_64__)
+    // Записать адрес до попытки раскрутить стек обработчика сигнала
+    if (unused && (signo == SIGSEGV || signo == SIGBUS || signo == SIGILL)) {
+        const ucontext_t *uc = unused;
+        ErrorFSigSafe("Xwayland: rip=%p base=%p\n",
+                      (void *)uc->uc_mcontext.gregs[REG_RIP], (void *)__ehdr_start);
+    }
+#endif
PATCH
	build_xwayland "$iris_src" "$work/xwayland-i915-build"
	meson install -C "$work/xwayland-i915-build" --no-rebuild --tags runtime --destdir "$work/iris-stage"
	copy "$work/iris-stage/bin/Xwayland" bin/Xwayland-i915
fi
copy "$xwayland/COPYING" usr/share/licenses/labwc/xwayland-COPYING

if [[ ! -d $work/swaybg-1.2.2 ]]; then
	bsdtar -xf "$work/swaybg.tar.gz" -C "$work"
fi

meson setup "$work/swaybg-build" "$work/swaybg-1.2.2" --wipe --cross-file "$work/cross.ini" \
	--prefix=/usr --libdir=lib --buildtype=release -Dgdk-pixbuf=disabled \
	-Dman-pages=disabled -Dwerror=true
ninja -C "$work/swaybg-build" -j"$JOBS"
copy "$work/swaybg-build/swaybg" usr/libexec/labwc/swaybg

wayland-scanner client-header "$work/swaybg-1.2.2/wlr-layer-shell-unstable-v1.xml" \
	"$work/layer-shell.h"
wayland-scanner private-code "$work/swaybg-1.2.2/wlr-layer-shell-unstable-v1.xml" \
	"$work/layer-shell.c"
wayland-scanner private-code "$work/sdk/usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml" \
	"$work/xdg-shell.c"
wayland-scanner client-header "$wlroots/protocol/wlr-foreign-toplevel-management-unstable-v1.xml" \
	"$work/foreign-toplevel.h"
wayland-scanner private-code "$wlroots/protocol/wlr-foreign-toplevel-management-unstable-v1.xml" \
	"$work/foreign-toplevel.c"

panel_cflags=$(pkg-config --cflags wayland-client cairo)
panel_libs=$(pkg-config --libs wayland-client cairo)
SYNAPSE_LINK_MODE=dynamic "$CC" -std=c11 -O2 -Wall -Wextra -Werror \
	-I"$work" -I"$SDK/include" $panel_cflags "$port/panel.c" \
	"$work/layer-shell.c" "$work/foreign-toplevel.c" "$work/xdg-shell.c" $panel_libs \
	-Wl,-rpath-link,"$alias_path/usr/lib" \
	-Wl,-rpath,/usr/lib/labwc/runtime:/usr/lib/weston/runtime:/usr/lib \
	-o "$work/synapse-panel"
SYNAPSE_LINK_MODE=dynamic "$CC" -std=c11 -O2 -Wall -Wextra -Werror \
    -D_GNU_SOURCE "$port/render-probe.c" -o "$work/render-probe"
copy "$work/render-probe" usr/libexec/labwc/render-probe
copy "$work/synapse-panel" usr/libexec/labwc/synapse-panel

if [[ $TARGET_ARCH == aarch64 ]]; then
    SYNAPSE_LINK_MODE=dynamic "$CC" -std=c11 -O2 -Wall -Wextra -Werror -I"$work" \
        $(pkg-config --cflags wayland-client) "$port/pi-window-timing.c" "$work/foreign-toplevel.c" \
        $(pkg-config --libs wayland-client) -Wl,-rpath-link,"$alias_path/usr/lib" \
        -Wl,-rpath,/usr/lib/labwc/runtime:/usr/lib/weston/runtime:/usr/lib -o "$work/pi-window-timing"
    copy "$work/pi-window-timing" usr/libexec/labwc/pi-window-timing
fi

fetch "https://dl-cdn.alpinelinux.org/alpine/v3.22/community/x86_64/wvkbd-0.16-r0.apk" \
    bbe863dc2a63b28be67219ab8d8ef653d1f71558ebb5b1df1bab59239cf79d58 "$work/wvkbd.apk"
bsdtar -xOf "$work/wvkbd.apk" usr/bin/wvkbd-mobintl > "$work/wvkbd-mobintl"
chmod 755 "$work/wvkbd-mobintl"
copy "$work/wvkbd-mobintl" usr/libexec/labwc/wvkbd-mobintl
fetch "https://raw.githubusercontent.com/jjsullivan5196/wvkbd/v0.16/LICENSE" \
    3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986 "$work/wvkbd-LICENSE"
copy "$work/wvkbd-LICENSE" usr/share/licenses/labwc/wvkbd-LICENSE

copy "$work/swaybg-1.2.2/LICENSE" usr/share/licenses/labwc/swaybg-LICENSE
copy "$port/Desktop-dark.png" usr/share/backgrounds/synapse/Desktop-dark.png
copy "$port/Desktop-light.png" usr/share/backgrounds/synapse/Desktop-light.png
copy "$port/autostart" etc/xdg/labwc/autostart
copy "$port/menu.xml" etc/xdg/labwc/menu.xml
copy "$port/rc.xml" etc/xdg/labwc/rc.xml
copy "$port/themerc" usr/share/themes/SynapseOS-Dark/openbox-3/themerc
mkdir -p "$payload/usr/share/themes/synapse-classic/openbox-3"
cat >"$payload/usr/share/themes/synapse-classic/openbox-3/themerc" <<'THEME'
border.width: 1
window.active.border.color: #185c91
window.inactive.border.color: #d8dfe3
window.active.title.bg.color: #185c91
window.inactive.title.bg.color: #f4f6f7
window.*.title.bg: Solid
window.active.label.text.color: #ffffff
window.inactive.label.text.color: #606c75
window.label.text.justify: left
window.button.width: 30
window.button.height: 30
window.button.spacing: 2
window.button.hover.bg.color: #104974
window.button.hover.bg.corner-radius: 0
window.active.button.unpressed.image.color: #ffffff
window.inactive.button.unpressed.image.color: #606c75
menu.border.width: 1
menu.border.color: #185c91
menu.items.bg.color: #ffffff
menu.items.text.color: #30363a
menu.items.active.bg.color: #006699
menu.items.active.text.color: #ffffff
menu.title.bg.color: #f4f6f7
menu.title.text.color: #30363a
osd.bg.color: #ffffff
osd.border.color: #185c91
osd.label.text.color: #30363a
THEME

themes="$work/openbox-theme-collections-8da2d26201f937e34d7fab71dc8e64d6ce4c94e0"
if [[ ! -d $themes ]]; then
	bsdtar -xf "$work/openbox-themes.tar.gz" -C "$work"
fi

for theme in Numix-Clone Arc-Clone Penumbra; do
	mkdir -p "$payload/usr/share/themes/$theme"
	cp -a "$themes/$theme/openbox-3" "$payload/usr/share/themes/$theme/"
done

copy "$themes/LICENSE" usr/share/licenses/labwc/openbox-theme-collections-LICENSE

runtime_deps usr/lib/labwc/runtime "$work/sdk/usr/lib" "$work/wlroots-stage/usr/lib" \
	"$BUILD_ROOT/mesa/llvm/root/usr/lib" "$BUILD_ROOT/mesa/payload/usr/lib" \
	"$BUILD_ROOT/openjdk/payload/usr/lib/jvm/java-21-openjdk/lib"
rm -f "$payload/usr/lib/labwc/runtime/libLLVM.so.19.1" \
	"$payload/usr/lib/labwc/runtime/libgallium-24.3.4.so" \
	"$payload/usr/lib/labwc/runtime/libglapi.so.0" \
	"$payload/usr/lib/labwc/runtime/libGL.so.1"
