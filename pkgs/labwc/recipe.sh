# recipe.sh: Собрать Labwc и wlroots для вложенного Wayland-сеанса
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: synapse-x86_64-v1
# Описание: Использовать системный Wayland SDK и закрытые библиотеки пакета
# Подсистема: сборка пакетов
# Первое изменение: 28.10.2026
# Последнее изменение: 15.12.2026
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

meson setup "$work/xwayland-build" "$xwayland" --wipe --cross-file "$work/cross.ini" \
	--prefix=/usr --libdir=lib --bindir=/bin --buildtype=release -Dglamor=true -Dglx=true \
	-Ddri3=true -Ddrm=false -Dxvfb=false -Dxdmcp=false -Dsecure-rpc=false \
	-Dxwayland_ei=false -Dsha1=libmd -Doptimization=2 -Ddocs=false \
	-Ddevel-docs=false -Ddocs-pdf=false -Dauto_features=disabled -Dwerror=true \
	"-Dc_link_args=-L$alias_path/usr/lib -Wl,-rpath-link,$alias_path/usr/lib -Wl,--no-as-needed $alias_path/usr/lib/libLLVM.so.19.1"
ninja -C "$work/xwayland-build" -j"$JOBS"
copy "$work/xwayland-build/hw/xwayland/Xwayland" bin/Xwayland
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
