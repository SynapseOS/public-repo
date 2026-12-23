# Зависимости выходных файлов
$(BUILD_ROOT)/tqftpserv/.built: | libqrtr
$(BUILD_ROOT)/pd-mapper/.built: | libqrtr liblzma
$(BUILD_ROOT)/rmtfs/.built: | libqrtr
$(BUILD_ROOT)/labwc/.built: | weston opengl
$(BUILD_ROOT)/curl/.built: | openssl
$(BUILD_ROOT)/nginx/.built: | openssl pcre2 zlib
$(BUILD_ROOT)/wget/.built: | openssl
$(BUILD_ROOT)/python/.built: | openssl zlib sqlite
$(BUILD_ROOT)/git/.built: | curl openssl zlib
$(BUILD_ROOT)/libstdcxx/.built: | $(SDK)/.ready
$(BUILD_ROOT)/libstdcxx-headers-a/.built: | libstdcxx
$(BUILD_ROOT)/libstdcxx-headers-b/.built: | libstdcxx
$(BUILD_ROOT)/binutils/.built: | libstdcxx
$(BUILD_ROOT)/gcc/.built: | binutils libstdcxx libstdcxx-headers-a libstdcxx-headers-b m4
$(BUILD_ROOT)/posix-bench/.built: | $(SDK)/.ready
$(BUILD_ROOT)/open-posix-testsuite/.built: | $(SDK)/.ready
$(BUILD_ROOT)/mc/.built: | glib pcre2 $(SDK)/.ncurses-ready
$(BUILD_ROOT)/glib/.built: | pcre2
$(BUILD_ROOT)/glib-gio/.built: | glib libffi zlib
$(BUILD_ROOT)/qrtr-glib/.built: | glib-gio pcre2 libffi zlib
$(BUILD_ROOT)/libqmi/.built: | qrtr-glib
$(BUILD_ROOT)/json-glib/.built: | glib-gio
$(BUILD_ROOT)/bubblewrap/.built: | libcap
$(BUILD_ROOT)/xdg-dbus-proxy/.built: | glib-gio
$(BUILD_ROOT)/synapse-openuri-portal/.built: | glib-gio
$(BUILD_ROOT)/libassuan/.built: | libgpg-error
$(BUILD_ROOT)/libgcrypt/.built: | libgpg-error
$(BUILD_ROOT)/libksba/.built: | libgpg-error
$(BUILD_ROOT)/gnupg/.built: | sqlite libgcrypt libksba npth libassuan zlib
$(BUILD_ROOT)/gpgme/.built: | libassuan
$(BUILD_ROOT)/libarchive/.built: | zlib
$(BUILD_ROOT)/dpkg-deb/.built: | zlib liblzma libmd gnu-tar
$(BUILD_ROOT)/debian-dpkg/.built: | dpkg-deb zlib liblzma libmd
$(BUILD_ROOT)/apt/.built: | zlib liblzma libbz2 liblz4 libxxhash openssl libstdcxx glibc debian-dpkg gnupg debian-archive-keyring
$(BUILD_ROOT)/libpng/.built: | zlib
$(BUILD_ROOT)/gdk-pixbuf/.built: | glib-gio libpng
$(BUILD_ROOT)/libxmlb/.built: | glib-gio liblzma
$(BUILD_ROOT)/appstream/.built: | libcurl libxml2 libfyaml libxmlb openssl-pic
$(BUILD_ROOT)/flatpak/.built: | appstream gdk-pixbuf libostree libcap libarchive libseccomp fuse3 bubblewrap xdg-dbus-proxy
$(BUILD_ROOT)/flatpak/.built: | qemu-i386 synapse-openuri-portal
$(BUILD_ROOT)/libcurl/.built: | openssl
$(BUILD_ROOT)/libostree/.built: | glib-gio libffi pcre2 zlib liblzma libe2p libcurl openssl
$(BUILD_ROOT)/libostree/.built: | openssl-pic
$(BUILD_ROOT)/libostree/.built: | gpgme
$(BUILD_ROOT)/dbus/.built: | expat
$(BUILD_ROOT)/glibc-dev/.built: | glibc
$(BUILD_ROOT)/less/.built: | $(SDK)/.ncurses-ready
$(BUILD_ROOT)/htop/.built $(BUILD_ROOT)/zsh/.built: | $(SDK)/.ncurses-ready
$(BUILD_ROOT)/oh-my-zsh/.built: | zsh
$(BUILD_ROOT)/screen/.built: | $(SDK)/.ncurses-ready
$(BUILD_ROOT)/vim/.built: | $(SDK)/.ncurses-ready
$(BUILD_ROOT)/links/.built: | $(SDK)/.mbedtls-ready
$(BUILD_ROOT)/setup/.built: | $(SDK)/.mbedtls-ready
$(BUILD_ROOT)/tcpdump/.built: | libpcap
$(BUILD_ROOT)/nmap/.built: | libpcap
$(BUILD_ROOT)/nmap/.built: | libstdcxx zlib openssl
$(BUILD_ROOT)/mindustry/.built: | openjdk-current
$(BUILD_ROOT)/openjdk-current/.built: | openjdk
$(BUILD_ROOT)/mesa/.built: | openjdk vulkan-loader
$(BUILD_ROOT)/opengl/.built: | mesa
$(BUILD_ROOT)/weston/.built: | mesa
$(BUILD_ROOT)/glfw/.built: | weston mesa
$(BUILD_ROOT)/wayland-client/.built: | weston
$(BUILD_ROOT)/xkeyboard-config/.built: | weston
$(BUILD_ROOT)/sdl2/.built: | mesa wayland-client
$(BUILD_ROOT)/mindustry-desktop/.built: | mindustry opengl sdl2
$(BUILD_ROOT)/synbench/.built: | synlibc
$(BUILD_ROOT)/nmap-nse-a/.built: | nmap
$(BUILD_ROOT)/nmap-nse-b/.built: | nmap
$(BUILD_ROOT)/nmap-nselib/.built: | nmap
$(BUILD_ROOT)/open-posix-testsuite-data-1/.built: | open-posix-testsuite
$(BUILD_ROOT)/open-posix-testsuite-data-2/.built: | open-posix-testsuite
$(BUILD_ROOT)/open-posix-testsuite-data-3/.built: | open-posix-testsuite
$(BUILD_ROOT)/open-posix-testsuite-data-4/.built: | open-posix-testsuite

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
$(BUILD_ROOT)/qt6-base/.built: $(ROOT)/build/cxx-shared.sh | weston opengl qt6-llvm-runtime libcurl pcre2
$(BUILD_ROOT)/live-control/.built: $(ROOT)/pkgs/qt6-base/launch.c | qt6-base labwc
$(BUILD_ROOT)/synapse-agent/.built $(BUILD_ROOT)/synapse-session/.built: $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh | qt6-base
$(BUILD_ROOT)/qt6-wayland/.built: | qt6-base
$(BUILD_ROOT)/synapse-link/.built: $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh | qt6-wayland
$(BUILD_ROOT)/wayland-pattern-test/.built: $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh | qt6-wayland
$(BUILD_ROOT)/synapse-files/.built: $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh | qt6-wayland
ifneq ($(and $(filter aarch64,$(TARGET_ARCH)),$(strip $(ARM64_DESKTOP_SYSROOT)),$(strip $(ARM64_DESKTOP_TREE))),)
# Для уже подготовленного сеанса использовать его AArch64 SDK и приложения.
QT_DESKTOP_INPUTS := $(ARM64_DESKTOP_SYSROOT)/usr/lib/libQt6Widgets.so $(ARM64_DESKTOP_SYSROOT)/usr/lib/libQt6Core.so
$(BUILD_ROOT)/synapse-desktop/.built: $(QT_DESKTOP_INPUTS) $(ARM64_DESKTOP_TREE)/bin/synapse-files $(ROOT)/pkgs/qt6-base/launch.c | synapse-store
$(BUILD_ROOT)/vlc/.built: $(QT_DESKTOP_INPUTS) $(ROOT)/pkgs/qt6-base/launch.c
$(BUILD_ROOT)/synapse-store/.built: $(QT_DESKTOP_INPUTS) $(ROOT)/pkgs/qt6-base/launch.c | setup
$(BUILD_ROOT)/synapse-recorder-desktop/.built: $(QT_DESKTOP_INPUTS) $(ARM64_DESKTOP_SYSROOT)/usr/lib/libwayland-client.so $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/pkgs/labwc/synapse-window-capture.xml $(ROOT)/pkgs/labwc/port.json
else
$(BUILD_ROOT)/synapse-desktop/.built: $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh | synapse-files synapse-store
$(BUILD_ROOT)/vlc/.built: $(ROOT)/build/cxx-shared.sh $(ROOT)/pkgs/qt6-base/launch.c | qt6-wayland
$(BUILD_ROOT)/synapse-store/.built: $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh | qt6-wayland setup
$(BUILD_ROOT)/synapse-recorder-desktop/.built: $(ROOT)/pkgs/qt6-base/launch.c | qt6-wayland labwc
endif
$(BUILD_ROOT)/go-runtime/.built: | go
$(BUILD_ROOT)/dos-launcher/.built: | qt6-base qt6-wayland
go: $(BUILD_ROOT)/go-runtime/.built

# Эти рецепты запускают компилятор из BUILD_ROOT, в том числе при прямом make <пакет>.
$(addprefix $(BUILD_ROOT)/,3x-ui/.built alertmanager/.built prometheus/.built caddy/.built): | go-runtime
$(BUILD_ROOT)/gitea/.built: | go-runtime
$(BUILD_ROOT)/prometheus/.built: | synapse-exporter

$(BUILD_ROOT)/synapse-recorder/.built: | zlib

$(BUILD_ROOT)/synapse-modules/.built: | qt6-base qt6-wayland
$(BUILD_ROOT)/synapse-devices/.built: | synapse-modules
$(BUILD_ROOT)/backup-qt/.built: $(ROOT)/pkgs/qt6-base/launch.c $(ROOT)/build/cxx-shared.sh | qt6-wayland
