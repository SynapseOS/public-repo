# recipe.sh: собрать PulseAudio с выводом через /dev/dsp
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: synapse-x86_64-v1
# Описание: звуковой сервер и клиентские библиотеки для графических приложений
# Подсистема: звуковые пакеты
# Первое изменение: 27.10.2026, последнее изменение: 17.12.2026
# Статус доступа: общедоступный

prepare
meson_pkg_config
export SYNAPSE_LINK_MODE=dynamic

# pkg-config у Meson ожидает ASCII в путях зависимостей
ascii_root=$(mktemp -d "${TMPDIR:-/tmp}/synapse-pulse-work.XXXXXX")
rmdir "$ascii_root"
ln -s "$work" "$ascii_root"
trap 'rm -f -- "$ascii_root"' EXIT

fetch "$(jq -er .sndfile_source "$spec")" "$(jq -er .sndfile_sha256 "$spec")" \
	"$work/sndfile.tar.xz"
fetch "$(jq -er .libtool_source "$spec")" "$(jq -er .libtool_sha256 "$spec")" \
	"$work/libtool.tar.xz"
fetch "$(jq -er .linux_headers_source "$spec")" \
	"$(jq -er .linux_headers_sha256 "$spec")" "$work/linux-libc-dev.deb"

mkdir -p "$work/sndfile-source" "$work/libtool-source" "$work/headers" "$work/sysroot/usr"
bsdtar -xf "$work/sndfile.tar.xz" -C "$work/sndfile-source"
bsdtar -xf "$work/libtool.tar.xz" -C "$work/libtool-source"
ar p "$work/linux-libc-dev.deb" data.tar.xz | tar -xJf - -C "$work/headers"
ln -sfn "$work/headers/usr/include/x86_64-linux-gnu/asm" "$work/headers/usr/include/asm"

rm -rf -- "$work/sndfile-build"
cmake -S "$work/sndfile-source/libsndfile-1.2.2" -B "$work/sndfile-build" \
	-DCMAKE_C_COMPILER="$CC" -DCMAKE_INSTALL_PREFIX="$ascii_root/sysroot/usr" \
	-DCMAKE_C_FLAGS="-O2 -fPIC -isystem $(gcc -print-file-name=include)" \
	-DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF -DENABLE_EXTERNAL_LIBS=OFF \
	-DBUILD_PROGRAMS=OFF -DBUILD_EXAMPLES=OFF -DENABLE_SSE2=OFF -DENABLE_BOW_DOCS=OFF
cmake --build "$work/sndfile-build" -j"$JOBS"
cmake --install "$work/sndfile-build"

mkdir -p "$work/libltdl-build"
(
	cd "$work/libltdl-build"
	CC="$CC" CFLAGS='-O2 -fPIC' \
		"$work/libtool-source/libtool-2.5.4/libltdl/configure" \
		--host=x86_64-linux-musl --prefix=/usr --enable-ltdl-install \
		--disable-shared --enable-static
	make -j"$JOBS"
	make DESTDIR="$work/sysroot" install
)

# Сборка не должна подтянуть libcap хоста через автопоиск Meson
sed -i "s/^cap_dep = cc.find_library('cap', required : false)$/cap_dep = dependency('', required : false)/" \
	"$source/meson.build"

cat >"$work/cross.ini" <<CROSS
[binaries]
c = '$CC'
ar = 'ar'
strip = 'strip'
pkg-config = '$PKG_CONFIG'

[host_machine]
system = 'linux'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'

[properties]
needs_exe_wrapper = true

[built-in options]
c_args = ['-O2', '-D__synapse__', '-I$ascii_root/sysroot/usr/include', '-I$ascii_root/headers/usr/include', '-isystem', '$(gcc -print-file-name=include)']
c_link_args = ['-L$ascii_root/sysroot/usr/lib', '-Wl,-rpath,/usr/lib']
CROSS

export PKG_CONFIG_LIBDIR="$ascii_root/sysroot/usr/lib/pkgconfig"
export PKG_CONFIG_SYSROOT_DIR="$ascii_root/sysroot"
rm -rf -- "$work/pulse-build" "$work/stage"
# USB Audio для Hollyland и Vault. Устройства принадлежат активному сеансу.
patch -d "$source" -p1 <<'USBMIC'
--- a/src/modules/module-pipe-source.c
+++ b/src/modules/module-pipe-source.c
@@ -71,6 +71,7 @@
     pa_thread_mq thread_mq;
     pa_rtpoll *rtpoll;

+    bool usbmic, vault;
     char *filename;
     int fd;

@@ -107,7 +108,7 @@
 #ifdef FIONREAD
             int l;

-            if (ioctl(u->fd, FIONREAD, &l) >= 0 && l > 0)
+            if (!u->usbmic && ioctl(u->fd, FIONREAD, &l) >= 0 && l > 0)
                 n = (size_t) l;
 #endif

@@ -133,8 +134,47 @@
         int ret;
         struct pollfd *pollfd;

+
+
+        if (u->usbmic) {
+            /* The isochronous queue has no poll callback. Bound the work per
+             * timer tick and release the exclusive reader as soon as idle. */
+            if (u->source->thread_info.state == PA_SOURCE_RUNNING) {
+                if (u->fd < 0)
+                    u->fd = pa_open_cloexec(u->filename, O_RDONLY | O_NONBLOCK | O_NOFOLLOW, 0);
+                if (u->fd < 0)
+                    goto fail;
+                pa_memchunk chunk = { .memblock = pa_memblock_new(u->core->mempool, (u->vault ? 1536 : 4608)) };
+                void *p = pa_memblock_acquire(chunk.memblock);
+                ssize_t n = read(u->fd, p, (u->vault ? 1536 : 4608));
+                int err = errno;
+                pa_memblock_release(chunk.memblock);
+                if (n > 0 && n % (u->vault ? 2 : 6) == 0) {
+                    chunk.length = (size_t)n;
+                    pa_source_post(u->source, &chunk);
+                }
+                pa_memblock_unref(chunk.memblock);
+                if ((n < 0 && err != EINTR && err != EAGAIN) || n == 0 || (n > 0 && n % (u->vault ? 2 : 6))) {
+                    pa_log("USB microphone capture failed: %s", n < 0 ? pa_cstrerror(err) : "invalid frame");
+                    goto fail;
+                }
+                pa_rtpoll_set_timer_relative(u->rtpoll, n == (u->vault ? 1536 : 4608) ? 100 : 2000);
+            } else {
+                if (u->fd >= 0) {
+                    pa_close(u->fd);
+                    u->fd = -1;
+                }
+                pa_rtpoll_set_timer_disabled(u->rtpoll);
+            }
+            ret = pa_rtpoll_run(u->rtpoll);
+            if (ret < 0)
+                goto fail;
+            if (ret == 0)
+                goto finish;
+            continue;
+        }
+
         pollfd = pa_rtpoll_item_get_pollfd(u->rtpoll_item, NULL);
-
         /* Try to read some data and pass it on to the source driver */
         if (u->source->thread_info.state == PA_SOURCE_RUNNING && pollfd->revents) {
             ssize_t l;
@@ -226,6 +266,7 @@
     }

     m->userdata = u = pa_xnew0(struct userdata, 1);
+    u->fd = -1;
     u->core = m->core;
     u->module = m;
     pa_memchunk_reset(&u->memchunk);
@@ -238,39 +279,56 @@

     u->filename = pa_runtime_path(pa_modargs_get_value(ma, "file", DEFAULT_FILE_NAME));

-    if (mkfifo(u->filename, 0666) < 0) {
-        pa_log("mkfifo('%s'): %s", u->filename, pa_cstrerror(errno));
-        goto fail;
+    u->vault = pa_streq(u->filename, "/dev/usbmic1");
+    u->usbmic = u->vault || pa_streq(u->filename, "/dev/usbmic0");
+    if (u->usbmic) {
+        if (ss.format != (u->vault ? PA_SAMPLE_S16LE : PA_SAMPLE_S24LE) || ss.rate != 48000 || ss.channels != (u->vault ? 1 : 2))
+            goto fail;
+        /* Open checks attachment and session access. Reading starts capture. */
+        int probe = pa_open_cloexec(u->filename, O_RDONLY | O_NONBLOCK | O_NOFOLLOW, 0);
+        if (probe < 0)
+            goto fail;
+        pa_close(probe);
     } else {
-        /* Our umask is 077, so the pipe won't be created with the requested
-         * permissions. Let's fix the permissions with chmod(). */
-        if (chmod(u->filename, 0666) < 0)
-            pa_log_warn("chomd('%s'): %s", u->filename, pa_cstrerror(errno));
-    }
-
-    if ((u->fd = pa_open_cloexec(u->filename, O_RDWR, 0)) < 0) {
-        pa_log("open('%s'): %s", u->filename, pa_cstrerror(errno));
-        goto fail;
-    }
-
-    pa_make_fd_nonblock(u->fd);
-
-    if (fstat(u->fd, &st) < 0) {
-        pa_log("fstat('%s'): %s", u->filename, pa_cstrerror(errno));
-        goto fail;
-    }
-
-    if (!S_ISFIFO(st.st_mode)) {
-        pa_log("'%s' is not a FIFO.", u->filename);
-        goto fail;
-    }
-
+        if (mkfifo(u->filename, 0666) < 0) {
+            pa_log("mkfifo('%s'): %s", u->filename, pa_cstrerror(errno));
+            goto fail;
+        } else {
+            /* Our umask is 077, so the pipe won't be created with the requested
+             * permissions. Let's fix the permissions with chmod(). */
+            if (chmod(u->filename, 0666) < 0)
+                pa_log_warn("chomd('%s'): %s", u->filename, pa_cstrerror(errno));
+        }
+
+        if ((u->fd = pa_open_cloexec(u->filename, O_RDWR, 0)) < 0) {
+            pa_log("open('%s'): %s", u->filename, pa_cstrerror(errno));
+            goto fail;
+        }
+
+        pa_make_fd_nonblock(u->fd);
+
+        if (fstat(u->fd, &st) < 0) {
+            pa_log("fstat('%s'): %s", u->filename, pa_cstrerror(errno));
+            goto fail;
+        }
+
+        if (!S_ISFIFO(st.st_mode)) {
+            pa_log("'%s' is not a FIFO.", u->filename);
+            goto fail;
+        }
+
+    }
     pa_source_new_data_init(&data);
     data.driver = __FILE__;
     data.module = m;
+    if (u->usbmic)
+        data.namereg_fail = true;
     pa_source_new_data_set_name(&data, pa_modargs_get_value(ma, "source_name", DEFAULT_SOURCE_NAME));
     pa_proplist_sets(data.proplist, PA_PROP_DEVICE_STRING, u->filename);
-    pa_proplist_setf(data.proplist, PA_PROP_DEVICE_DESCRIPTION, "Unix FIFO source %s", u->filename);
+    if (u->usbmic)
+        pa_proplist_sets(data.proplist, PA_PROP_DEVICE_DESCRIPTION, u->vault ? "Vault USB" : "Hollyland USB");
+    else
+        pa_proplist_setf(data.proplist, PA_PROP_DEVICE_DESCRIPTION, "Unix FIFO source %s", u->filename);
     pa_source_new_data_set_sample_spec(&data, &ss);
     pa_source_new_data_set_channel_map(&data, &map);

@@ -293,12 +351,14 @@

     pa_source_set_asyncmsgq(u->source, u->thread_mq.inq);
     pa_source_set_rtpoll(u->source, u->rtpoll);
-    pa_source_set_fixed_latency(u->source, pa_bytes_to_usec(pa_pipe_buf(u->fd), &u->source->sample_spec));
-
-    u->rtpoll_item = pa_rtpoll_item_new(u->rtpoll, PA_RTPOLL_NEVER, 1);
-    pollfd = pa_rtpoll_item_get_pollfd(u->rtpoll_item, NULL);
-    pollfd->fd = u->fd;
-    pollfd->events = pollfd->revents = 0;
+    pa_source_set_fixed_latency(u->source, pa_bytes_to_usec(u->usbmic ? (u->vault ? 384 : 1152) : pa_pipe_buf(u->fd), &u->source->sample_spec));
+
+    if (!u->usbmic) {
+        u->rtpoll_item = pa_rtpoll_item_new(u->rtpoll, PA_RTPOLL_NEVER, 1);
+        pollfd = pa_rtpoll_item_get_pollfd(u->rtpoll_item, NULL);
+        pollfd->fd = u->fd;
+        pollfd->events = pollfd->revents = 0;
+    }

     if (!(u->thread = pa_thread_new("pipe-source", thread_func, u))) {
         pa_log("Failed to create thread.");
@@ -360,7 +420,8 @@
         pa_rtpoll_free(u->rtpoll);

     if (u->filename) {
-        unlink(u->filename);
+        if (!u->usbmic)
+            unlink(u->filename);
         pa_xfree(u->filename);
     }

--- a/src/modules/module-pipe-sink.c
+++ b/src/modules/module-pipe-sink.c
@@ -76,6 +76,7 @@
     pa_thread_mq thread_mq;
     pa_rtpoll *rtpoll;

+    bool vault;
     char *filename;
     int fd;
     bool do_unlink_fifo;
@@ -121,7 +122,7 @@
 #ifdef FIONREAD
                 int l;

-                if (ioctl(u->fd, FIONREAD, &l) >= 0 && l > 0)
+                if (!u->vault && ioctl(u->fd, FIONREAD, &l) >= 0 && l > 0)
                     n = (size_t) l;
 #endif

@@ -370,11 +371,55 @@
         struct pollfd *pollfd;
         int ret;

-        pollfd = pa_rtpoll_item_get_pollfd(u->rtpoll_item, NULL);
-
         if (PA_UNLIKELY(u->sink->thread_info.rewind_requested))
             pa_sink_process_rewind(u->sink, 0);

+        if (u->vault) {
+            if (u->sink->thread_info.state == PA_SINK_RUNNING || (u->sink->thread_info.state == PA_SINK_IDLE && u->memchunk.length)) {
+                if (u->fd < 0)
+                    u->fd = pa_open_cloexec(u->filename, O_WRONLY | O_NONBLOCK | O_NOFOLLOW, 0);
+                if (u->fd < 0)
+                    goto fail;
+                /* Render integral USB frames. Keep unwritten samples until
+                 * the controller returns credit, including short writes. */
+                if (!u->memchunk.length)
+                    pa_sink_render_full(u->sink, u->buffer_size, &u->memchunk);
+                uint8_t *p = pa_memblock_acquire(u->memchunk.memblock);
+                ssize_t n = write(u->fd, p + u->memchunk.index, u->memchunk.length);
+                int err = errno;
+                pa_memblock_release(u->memchunk.memblock);
+                if ((n < 0 && err != EINTR && err != EAGAIN) || !n || (n > 0 && n % 192)) {
+                    pa_log("Vault USB playback failed: %s", n < 0 ? pa_cstrerror(err) : "invalid frame");
+                    goto fail;
+                }
+                if (n > 0) {
+                    u->memchunk.index += (size_t)n;
+                    u->memchunk.length -= (size_t)n;
+                    if (!u->memchunk.length) {
+                        pa_memblock_unref(u->memchunk.memblock);
+                        pa_memchunk_reset(&u->memchunk);
+                    }
+                }
+                pa_rtpoll_set_timer_relative(u->rtpoll, n == 768 ? 1500 : 2000);
+            } else {
+                if (u->fd >= 0) {
+                    pa_close(u->fd);
+                    u->fd = -1;
+                }
+                if (u->memchunk.memblock) {
+                    pa_memblock_unref(u->memchunk.memblock);
+                    pa_memchunk_reset(&u->memchunk);
+                }
+                pa_rtpoll_set_timer_disabled(u->rtpoll);
+            }
+            ret = pa_rtpoll_run(u->rtpoll);
+            if (ret < 0)
+                goto fail;
+            if (ret == 0)
+                goto finish;
+            continue;
+        }
+        pollfd = pa_rtpoll_item_get_pollfd(u->rtpoll_item, NULL);
         /* Render some data and write it to the fifo */
         if (PA_SINK_IS_OPENED(u->sink->thread_info.state)) {
             if (pollfd->revents) {
@@ -437,6 +482,7 @@
     }

     u = pa_xnew0(struct userdata, 1);
+    u->fd = -1;
     u->core = m->core;
     u->module = m;
     m->userdata = u;
@@ -458,35 +504,45 @@
     u->filename = pa_runtime_path(pa_modargs_get_value(ma, "file", DEFAULT_FILE_NAME));
     u->do_unlink_fifo = false;

-    if (mkfifo(u->filename, 0666) < 0) {
-        if (errno != EEXIST) {
-            pa_log("mkfifo('%s'): %s", u->filename, pa_cstrerror(errno));
-            goto fail;
-        }
+    u->vault = pa_streq(u->filename, "/dev/usbphones0");
+    if (u->vault) {
+        if (ss.format != PA_SAMPLE_S16LE || ss.rate != 48000 || ss.channels != 2 || u->use_system_clock_for_timing)
+            goto fail;
+        int fd = pa_open_cloexec(u->filename, O_WRONLY | O_NONBLOCK | O_NOFOLLOW, 0);
+        if (fd < 0)
+            goto fail;
+        pa_close(fd);
     } else {
-        u->do_unlink_fifo = true;
-
-        /* Our umask is 077, so the pipe won't be created with the requested
-         * permissions. Let's fix the permissions with chmod(). */
-        if (chmod(u->filename, 0666) < 0)
-            pa_log_warn("chomd('%s'): %s", u->filename, pa_cstrerror(errno));
-    }
-
-    if ((u->fd = pa_open_cloexec(u->filename, O_RDWR, 0)) < 0) {
-        pa_log("open('%s'): %s", u->filename, pa_cstrerror(errno));
-        goto fail;
-    }
-
-    pa_make_fd_nonblock(u->fd);
-
-    if (fstat(u->fd, &st) < 0) {
-        pa_log("fstat('%s'): %s", u->filename, pa_cstrerror(errno));
-        goto fail;
-    }
-
-    if (!S_ISFIFO(st.st_mode)) {
-        pa_log("'%s' is not a FIFO.", u->filename);
-        goto fail;
+        if (mkfifo(u->filename, 0666) < 0) {
+            if (errno != EEXIST) {
+                pa_log("mkfifo('%s'): %s", u->filename, pa_cstrerror(errno));
+                goto fail;
+            }
+        } else {
+            u->do_unlink_fifo = true;
+
+            /* Our umask is 077, so the pipe won't be created with the requested
+             * permissions. Let's fix the permissions with chmod(). */
+            if (chmod(u->filename, 0666) < 0)
+                pa_log_warn("chomd('%s'): %s", u->filename, pa_cstrerror(errno));
+        }
+
+        if ((u->fd = pa_open_cloexec(u->filename, O_RDWR, 0)) < 0) {
+            pa_log("open('%s'): %s", u->filename, pa_cstrerror(errno));
+            goto fail;
+        }
+
+        pa_make_fd_nonblock(u->fd);
+
+        if (fstat(u->fd, &st) < 0) {
+            pa_log("fstat('%s'): %s", u->filename, pa_cstrerror(errno));
+            goto fail;
+        }
+
+        if (!S_ISFIFO(st.st_mode)) {
+            pa_log("'%s' is not a FIFO.", u->filename);
+            goto fail;
+        }
     }

     pa_sink_new_data_init(&data);
@@ -494,7 +550,11 @@
     data.module = m;
     pa_sink_new_data_set_name(&data, pa_modargs_get_value(ma, "sink_name", DEFAULT_SINK_NAME));
     pa_proplist_sets(data.proplist, PA_PROP_DEVICE_STRING, u->filename);
-    pa_proplist_setf(data.proplist, PA_PROP_DEVICE_DESCRIPTION, "Unix FIFO sink %s", u->filename);
+    if (u->vault) {
+        data.namereg_fail = true;
+        pa_proplist_sets(data.proplist, PA_PROP_DEVICE_DESCRIPTION, "XiiSound Vault USB");
+    } else
+        pa_proplist_setf(data.proplist, PA_PROP_DEVICE_DESCRIPTION, "Unix FIFO sink %s", u->filename);
     pa_sink_new_data_set_sample_spec(&data, &ss);
     pa_sink_new_data_set_channel_map(&data, &map);

@@ -526,7 +586,7 @@

     u->bytes_dropped = 0;
     u->fifo_error = false;
-    u->buffer_size = pa_frame_align(pa_pipe_buf(u->fd), &u->sink->sample_spec);
+    u->buffer_size = pa_frame_align(u->vault ? 768 : pa_pipe_buf(u->fd), &u->sink->sample_spec);
     if (u->use_system_clock_for_timing) {
         u->block_usec = pa_bytes_to_usec(u->buffer_size, &u->sink->sample_spec);
         pa_sink_set_latency_range(u->sink, 0, u->block_usec);
@@ -537,10 +597,12 @@
     }
     pa_sink_set_max_request(u->sink, u->buffer_size);

-    u->rtpoll_item = pa_rtpoll_item_new(u->rtpoll, PA_RTPOLL_NEVER, 1);
-    pollfd = pa_rtpoll_item_get_pollfd(u->rtpoll_item, NULL);
-    pollfd->fd = u->fd;
-    pollfd->events = pollfd->revents = 0;
+    if (!u->vault) {
+        u->rtpoll_item = pa_rtpoll_item_new(u->rtpoll, PA_RTPOLL_NEVER, 1);
+        pollfd = pa_rtpoll_item_get_pollfd(u->rtpoll_item, NULL);
+        pollfd->fd = u->fd;
+        pollfd->events = pollfd->revents = 0;
+    }

     if (!(u->thread = pa_thread_new("pipe-sink", thread_routine, u))) {
         pa_log("Failed to create thread.");
USBMIC

meson setup "$work/pulse-build" "$source" --cross-file "$work/cross.ini" \
	--prefix=/usr --libdir=lib --buildtype=release --wrap-mode=nofallback \
	-Dauto_features=disabled -Ddaemon=true -Dclient=true -Doss-output=enabled \
	-Ddatabase=simple -Ddoxygen=false -Dman=false -Dtests=false \
	-Ddefault_library=shared

# Ядро пока не предоставляет futex PI, поэтому mutex использует обычный протокол
sed -i '/^#define HAVE_PTHREAD_PRIO_INHERIT 1$/d' "$work/pulse-build/config.h"
ninja -C "$work/pulse-build" -j"$JOBS"
DESTDIR="$work/stage" meson install -C "$work/pulse-build"

while IFS= read -r -d '' file; do
	path=${file#"$work/stage/"}
	copy "$file" "$path"
done < <(find "$work/stage/etc" "$work/stage/usr" \( -type f -o -type l \) -print0)

copy "$source/LICENSE" usr/share/licenses/pulseaudio-oss/LICENSE
copy "$work/sndfile-source/libsndfile-1.2.2/COPYING" \
	usr/share/licenses/pulseaudio-oss/libsndfile-COPYING
copy "$work/libtool-source/libtool-2.5.4/COPYING" \
	usr/share/licenses/pulseaudio-oss/libtool-COPYING
