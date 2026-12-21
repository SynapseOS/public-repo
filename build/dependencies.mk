# Зависимости выходных файлов
$(BUILD_ROOT)/tqftpserv/.built: $(BUILD_ROOT)/libqrtr/.built
$(BUILD_ROOT)/pd-mapper/.built: $(BUILD_ROOT)/libqrtr/.built $(BUILD_ROOT)/liblzma/.built
$(BUILD_ROOT)/rmtfs/.built: $(BUILD_ROOT)/libqrtr/.built
$(BUILD_ROOT)/labwc/.built: $(BUILD_ROOT)/weston/.built $(BUILD_ROOT)/opengl/.built
$(BUILD_ROOT)/curl/.built: $(BUILD_ROOT)/openssl/.built
$(BUILD_ROOT)/nginx/.built: $(BUILD_ROOT)/openssl/.built $(BUILD_ROOT)/pcre2/.built $(BUILD_ROOT)/zlib/.built
$(BUILD_ROOT)/wget/.built: $(BUILD_ROOT)/openssl/.built
$(BUILD_ROOT)/python/.built: $(BUILD_ROOT)/openssl/.built $(BUILD_ROOT)/zlib/.built $(BUILD_ROOT)/sqlite/.built
$(BUILD_ROOT)/git/.built: $(BUILD_ROOT)/curl/.built $(BUILD_ROOT)/openssl/.built $(BUILD_ROOT)/zlib/.built
$(BUILD_ROOT)/libstdcxx/.built: $(SDK)/.ready
$(BUILD_ROOT)/libstdcxx-headers-a/.built: $(BUILD_ROOT)/libstdcxx/.built
$(BUILD_ROOT)/libstdcxx-headers-b/.built: $(BUILD_ROOT)/libstdcxx/.built
$(BUILD_ROOT)/binutils/.built: $(BUILD_ROOT)/libstdcxx/.built
$(BUILD_ROOT)/gcc/.built: $(BUILD_ROOT)/binutils/.built $(BUILD_ROOT)/libstdcxx/.built \
	$(BUILD_ROOT)/libstdcxx-headers-a/.built $(BUILD_ROOT)/libstdcxx-headers-b/.built $(BUILD_ROOT)/m4/.built
$(BUILD_ROOT)/posix-bench/.built: $(SDK)/.ready
$(BUILD_ROOT)/open-posix-testsuite/.built: $(SDK)/.ready
$(BUILD_ROOT)/mc/.built: $(BUILD_ROOT)/glib/.built $(BUILD_ROOT)/pcre2/.built $(SDK)/.ncurses-ready
$(BUILD_ROOT)/glib/.built: $(BUILD_ROOT)/pcre2/.built
$(BUILD_ROOT)/glib-gio/.built: $(BUILD_ROOT)/glib/.built $(BUILD_ROOT)/libffi/.built $(BUILD_ROOT)/zlib/.built
$(BUILD_ROOT)/qrtr-glib/.built: $(BUILD_ROOT)/glib-gio/.built $(BUILD_ROOT)/pcre2/.built \
	$(BUILD_ROOT)/libffi/.built $(BUILD_ROOT)/zlib/.built
$(BUILD_ROOT)/libqmi/.built: $(BUILD_ROOT)/qrtr-glib/.built
$(BUILD_ROOT)/json-glib/.built: $(BUILD_ROOT)/glib-gio/.built
$(BUILD_ROOT)/bubblewrap/.built: $(BUILD_ROOT)/libcap/.built
$(BUILD_ROOT)/xdg-dbus-proxy/.built: $(BUILD_ROOT)/glib-gio/.built
$(BUILD_ROOT)/synapse-openuri-portal/.built: $(BUILD_ROOT)/glib-gio/.built
$(BUILD_ROOT)/libassuan/.built: $(BUILD_ROOT)/libgpg-error/.built
$(BUILD_ROOT)/libgcrypt/.built: $(BUILD_ROOT)/libgpg-error/.built
$(BUILD_ROOT)/libksba/.built: $(BUILD_ROOT)/libgpg-error/.built
$(BUILD_ROOT)/gnupg/.built: $(BUILD_ROOT)/sqlite/.built $(BUILD_ROOT)/libgcrypt/.built $(BUILD_ROOT)/libksba/.built \
	$(BUILD_ROOT)/npth/.built $(BUILD_ROOT)/libassuan/.built $(BUILD_ROOT)/zlib/.built
$(BUILD_ROOT)/gpgme/.built: $(BUILD_ROOT)/libassuan/.built
$(BUILD_ROOT)/libarchive/.built: $(BUILD_ROOT)/zlib/.built
$(BUILD_ROOT)/dpkg-deb/.built: $(BUILD_ROOT)/zlib/.built $(BUILD_ROOT)/liblzma/.built \
	$(BUILD_ROOT)/libmd/.built $(BUILD_ROOT)/gnu-tar/.built
$(BUILD_ROOT)/debian-dpkg/.built: $(BUILD_ROOT)/dpkg-deb/.built $(BUILD_ROOT)/zlib/.built \
	$(BUILD_ROOT)/liblzma/.built $(BUILD_ROOT)/libmd/.built
$(BUILD_ROOT)/apt/.built: $(BUILD_ROOT)/zlib/.built $(BUILD_ROOT)/liblzma/.built \
	$(BUILD_ROOT)/libbz2/.built $(BUILD_ROOT)/liblz4/.built $(BUILD_ROOT)/libxxhash/.built \
	$(BUILD_ROOT)/openssl/.built $(BUILD_ROOT)/libstdcxx/.built $(BUILD_ROOT)/glibc/.built \
	$(BUILD_ROOT)/debian-dpkg/.built \
	$(BUILD_ROOT)/gnupg/.built $(BUILD_ROOT)/debian-archive-keyring/.built
$(BUILD_ROOT)/libpng/.built: $(BUILD_ROOT)/zlib/.built
$(BUILD_ROOT)/gdk-pixbuf/.built: $(BUILD_ROOT)/glib-gio/.built $(BUILD_ROOT)/libpng/.built
$(BUILD_ROOT)/libxmlb/.built: $(BUILD_ROOT)/glib-gio/.built $(BUILD_ROOT)/liblzma/.built
$(BUILD_ROOT)/appstream/.built: $(BUILD_ROOT)/glib-gio/.built $(BUILD_ROOT)/libcurl/.built \
	$(BUILD_ROOT)/libxml2/.built $(BUILD_ROOT)/libfyaml/.built $(BUILD_ROOT)/libxmlb/.built \
	$(BUILD_ROOT)/openssl-pic/.built
$(BUILD_ROOT)/flatpak/.built: $(BUILD_ROOT)/appstream/.built $(BUILD_ROOT)/gdk-pixbuf/.built \
	$(BUILD_ROOT)/libostree/.built $(BUILD_ROOT)/json-glib/.built $(BUILD_ROOT)/libcap/.built \
	$(BUILD_ROOT)/libarchive/.built $(BUILD_ROOT)/libseccomp/.built $(BUILD_ROOT)/fuse3/.built \
	$(BUILD_ROOT)/bubblewrap/.built $(BUILD_ROOT)/xdg-dbus-proxy/.built
$(BUILD_ROOT)/flatpak/.built: $(BUILD_ROOT)/qemu-i386/.built $(BUILD_ROOT)/synapse-openuri-portal/.built
$(BUILD_ROOT)/libcurl/.built: $(BUILD_ROOT)/openssl/.built
$(BUILD_ROOT)/libostree/.built: $(BUILD_ROOT)/glib-gio/.built $(BUILD_ROOT)/libffi/.built \
	$(BUILD_ROOT)/pcre2/.built $(BUILD_ROOT)/zlib/.built $(BUILD_ROOT)/liblzma/.built \
	$(BUILD_ROOT)/libe2p/.built $(BUILD_ROOT)/libcurl/.built $(BUILD_ROOT)/openssl/.built
$(BUILD_ROOT)/libostree/.built: $(BUILD_ROOT)/openssl-pic/.built
$(BUILD_ROOT)/libostree/.built: $(BUILD_ROOT)/gpgme/.built
$(BUILD_ROOT)/dbus/.built: $(BUILD_ROOT)/expat/.built
$(BUILD_ROOT)/glibc-dev/.built: $(BUILD_ROOT)/glibc/.built
$(BUILD_ROOT)/less/.built: $(SDK)/.ncurses-ready
$(BUILD_ROOT)/htop/.built $(BUILD_ROOT)/zsh/.built: $(SDK)/.ncurses-ready
$(BUILD_ROOT)/oh-my-zsh/.built: $(BUILD_ROOT)/zsh/.built
$(BUILD_ROOT)/screen/.built: $(SDK)/.ncurses-ready
$(BUILD_ROOT)/vim/.built: $(SDK)/.ncurses-ready
$(BUILD_ROOT)/links/.built: $(SDK)/.mbedtls-ready
$(BUILD_ROOT)/setup/.built: $(SDK)/.mbedtls-ready
$(BUILD_ROOT)/tcpdump/.built: $(BUILD_ROOT)/libpcap/.built
$(BUILD_ROOT)/nmap/.built: $(BUILD_ROOT)/libpcap/.built
$(BUILD_ROOT)/nmap/.built: $(BUILD_ROOT)/libstdcxx/.built $(BUILD_ROOT)/zlib/.built $(BUILD_ROOT)/openssl/.built
$(BUILD_ROOT)/mindustry/.built: $(BUILD_ROOT)/openjdk-current/.built
$(BUILD_ROOT)/openjdk-current/.built: $(BUILD_ROOT)/openjdk/.built
$(BUILD_ROOT)/mesa/.built: $(BUILD_ROOT)/openjdk/.built $(BUILD_ROOT)/vulkan-loader/.built
$(BUILD_ROOT)/opengl/.built: $(BUILD_ROOT)/mesa/.built
$(BUILD_ROOT)/weston/.built: $(BUILD_ROOT)/mesa/.built
$(BUILD_ROOT)/glfw/.built: $(BUILD_ROOT)/weston/.built $(BUILD_ROOT)/mesa/.built
$(BUILD_ROOT)/wayland-client/.built: $(BUILD_ROOT)/weston/.built
$(BUILD_ROOT)/xkeyboard-config/.built: $(BUILD_ROOT)/weston/.built
$(BUILD_ROOT)/sdl2/.built: $(BUILD_ROOT)/mesa/.built $(BUILD_ROOT)/wayland-client/.built
$(BUILD_ROOT)/mindustry-desktop/.built: $(BUILD_ROOT)/mindustry/.built $(BUILD_ROOT)/opengl/.built $(BUILD_ROOT)/sdl2/.built
$(BUILD_ROOT)/synbench/.built: $(BUILD_ROOT)/synlibc/.built
$(BUILD_ROOT)/nmap-nse-a/.built: $(BUILD_ROOT)/nmap/.built
$(BUILD_ROOT)/nmap-nse-b/.built: $(BUILD_ROOT)/nmap/.built
$(BUILD_ROOT)/nmap-nselib/.built: $(BUILD_ROOT)/nmap/.built
$(BUILD_ROOT)/open-posix-testsuite-data-1/.built: $(BUILD_ROOT)/open-posix-testsuite/.built
$(BUILD_ROOT)/open-posix-testsuite-data-2/.built: $(BUILD_ROOT)/open-posix-testsuite/.built
$(BUILD_ROOT)/open-posix-testsuite-data-3/.built: $(BUILD_ROOT)/open-posix-testsuite/.built
$(BUILD_ROOT)/open-posix-testsuite-data-4/.built: $(BUILD_ROOT)/open-posix-testsuite/.built

.PHONY: ncurses mbedtls
ncurses: $(SDK)/.ncurses-ready
mbedtls: $(SDK)/.mbedtls-ready
$(SDK)/.ncurses-ready: $(SDK)/.ready
	+$(MAKE) -C "$(SDK)/apps/apps/common/ncurses"
	@touch "$@"
$(SDK)/.mbedtls-ready: $(SDK)/.ready
	+$(MAKE) -C "$(SDK)/apps/apps/common/mbedtls"
	@touch "$@"
$(BUILD_ROOT)/sdl2/.built: $(ROOT)/pkgs/mindustry-desktop/SDL_synapsevideo.c
$(BUILD_ROOT)/qt6-llvm-runtime/.built: $(ROOT)/pkgs/qt6-base/runtime.sh
$(BUILD_ROOT)/qt6-base/.built: $(BUILD_ROOT)/weston/.built $(BUILD_ROOT)/opengl/.built \
	$(BUILD_ROOT)/qt6-llvm-runtime/.built $(BUILD_ROOT)/libcurl/.built \
	$(BUILD_ROOT)/pcre2/.built $(ROOT)/build/cxx-shared.sh
$(BUILD_ROOT)/live-control/.built: $(BUILD_ROOT)/qt6-base/.built $(BUILD_ROOT)/labwc/.built $(ROOT)/pkgs/qt6-base/launch.c
$(BUILD_ROOT)/synapse-agent/.built $(BUILD_ROOT)/synapse-session/.built: $(BUILD_ROOT)/qt6-base/.built $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh
$(BUILD_ROOT)/qt6-wayland/.built: $(BUILD_ROOT)/qt6-base/.built
$(BUILD_ROOT)/synapse-link/.built: $(BUILD_ROOT)/qt6-wayland/.built $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh
$(BUILD_ROOT)/wayland-pattern-test/.built: $(BUILD_ROOT)/qt6-wayland/.built \
	$(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh
$(BUILD_ROOT)/synapse-files/.built: $(BUILD_ROOT)/qt6-wayland/.built $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh
ifneq ($(and $(filter aarch64,$(TARGET_ARCH)),$(strip $(ARM64_DESKTOP_SYSROOT)),$(strip $(ARM64_DESKTOP_TREE))),)
# Для уже подготовленного сеанса использовать его AArch64 SDK и приложения.
QT_DESKTOP_INPUTS := $(ARM64_DESKTOP_SYSROOT)/usr/lib/libQt6Widgets.so $(ARM64_DESKTOP_SYSROOT)/usr/lib/libQt6Core.so
$(BUILD_ROOT)/synapse-desktop/.built: $(QT_DESKTOP_INPUTS) $(ARM64_DESKTOP_TREE)/bin/synapse-files $(BUILD_ROOT)/synapse-store/.built $(ROOT)/pkgs/qt6-base/launch.c
$(BUILD_ROOT)/vlc/.built: $(QT_DESKTOP_INPUTS) $(ROOT)/pkgs/qt6-base/launch.c
$(BUILD_ROOT)/synapse-store/.built: $(QT_DESKTOP_INPUTS) $(BUILD_ROOT)/setup/.built $(ROOT)/pkgs/qt6-base/launch.c
$(BUILD_ROOT)/synapse-recorder-desktop/.built: $(QT_DESKTOP_INPUTS) $(ARM64_DESKTOP_SYSROOT)/usr/lib/libwayland-client.so $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/pkgs/labwc/synapse-window-capture.xml $(ROOT)/pkgs/labwc/port.json
else
$(BUILD_ROOT)/synapse-desktop/.built: $(BUILD_ROOT)/synapse-files/.built $(BUILD_ROOT)/synapse-store/.built \
	$(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh
$(BUILD_ROOT)/vlc/.built: $(BUILD_ROOT)/qt6-wayland/.built $(ROOT)/build/cxx-shared.sh $(ROOT)/pkgs/qt6-base/launch.c
$(BUILD_ROOT)/synapse-store/.built: $(BUILD_ROOT)/qt6-wayland/.built $(BUILD_ROOT)/setup/.built \
	$(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh
$(BUILD_ROOT)/synapse-recorder-desktop/.built: $(BUILD_ROOT)/qt6-wayland/.built $(BUILD_ROOT)/labwc/.built $(ROOT)/pkgs/qt6-base/launch.c
endif
$(BUILD_ROOT)/go-runtime/.built: $(BUILD_ROOT)/go/.built
go: $(BUILD_ROOT)/go-runtime/.built

# Эти рецепты запускают компилятор из BUILD_ROOT, в том числе при прямом make <пакет>.
$(addprefix $(BUILD_ROOT)/,3x-ui/.built alertmanager/.built prometheus/.built caddy/.built): $(BUILD_ROOT)/go-runtime/.built
$(BUILD_ROOT)/gitea/.built: $(BUILD_ROOT)/go-runtime/.built
$(BUILD_ROOT)/prometheus/.built: $(BUILD_ROOT)/synapse-exporter/.built

$(BUILD_ROOT)/synapse-recorder/.built: $(BUILD_ROOT)/zlib/.built

$(BUILD_ROOT)/synapse-modules/.built: $(BUILD_ROOT)/qt6-base/.built $(BUILD_ROOT)/qt6-wayland/.built
$(BUILD_ROOT)/synapse-devices/.built: $(BUILD_ROOT)/synapse-modules/.built
$(BUILD_ROOT)/backup-qt/.built: $(BUILD_ROOT)/qt6-wayland/.built $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh
