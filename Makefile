# Makefile: сборка публичных пакетов SynapseOS
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: AMD64 и ARM64, ABI: GNU Make
# Подсистема: сборка пакетов
# Первое изменение: 18.10.2026, последнее изменение: 03.12.2026
# Статус доступа: общедоступный
ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
SHELL := /bin/bash
.SHELLFLAGS := -eu -o pipefail -c
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
.SUFFIXES:
JOBS ?= 4
APPS ?=
export PUBLIC_PACKAGES_ROOT := $(ROOT)
ARCH ?= x86_64
ifneq ($(filter arm64 aarch64,$(ARCH)),)
TARGET_ARCH := aarch64
ARCH_SUFFIX := -aarch64
else ifneq ($(filter amd64 x86_64,$(ARCH)),)
TARGET_ARCH := x86_64
else
$(error Unsupported ARCH=$(ARCH))
endif
export TARGET_ARCH
BUILD_ROOT ?= $(ROOT)/pkgs/.work$(ARCH_SUFFIX)
OUT ?= $(ROOT)/out$(ARCH_SUFFIX)
SDK ?= $(ROOT)/.sdk$(ARCH_SUFFIX)
REPO_DIR ?= $(OUT)/repo
REPO_ID ?= official
GENERATION ?=
TTL ?= 2592000
SIGNING_PUBLIC_KEY ?= $(HOME)/.ssh/id_ed25519.pub
PACKAGE_FILES ?=
REPOSITORY_CC ?= cc
REPOSITORY_TOOL := $(BUILD_ROOT)/host-tools/repository
export REPO_DIR REPO_ID GENERATION TTL SIGNING_PUBLIC_KEY REPOSITORY_TOOL
export PATH := /usr/lib/ccache:$(BUILD_ROOT)/host-tools/root/usr/bin:$(PATH)
export CCACHE_DIR ?= $(abspath $(ROOT)/../.ccache)
export CCACHE_BASEDIR ?= $(ROOT)
export CCACHE_COMPILERCHECK ?= content
export CCACHE_MAXSIZE ?= 30G
export SYN_SOURCE_CACHE ?= $(ROOT)/pkgs/.work
export BISON_PKGDATADIR := $(BUILD_ROOT)/host-tools/root/usr/share/bison
export M4 := $(BUILD_ROOT)/host-tools/root/usr/bin/m4
unexport CC CXX AR LD NASM NASMFLAGS COMMON_CFLAGS COMMON_CPPFLAGS COMMON_LDFLAGS
export ROOT JOBS BUILD_ROOT OUT SDK
PACKAGES := $(sort $(notdir $(patsubst %/,%,$(dir $(wildcard $(ROOT)/pkgs/*/manifest.json)))))
SDK_INPUTS := $(shell find $(ROOT)/sdk -type f)
# Общие входы кэша хеширует build/package.sh --config
.PHONY: all list check check-tools host-tools sdk clean repository publish check-signing signing-key
.PHONY: build-config force-package $(PACKAGES)
all: native $(PACKAGES)
force-package:
list:
	@printf '%s\n' $(PACKAGES)
check-tools: host-tools
	@for tool in bash jq curl sha256sum tar bsdtar patch flock make gcc readelf; do \
		command -v $$tool >/dev/null; \
	done
check: check-tools
	@for script in build/*.sh pkgs/*/recipe.sh; do \
		bash -n "$$script"; \
	done
	@for spec in pkgs/*/*.json; do \
		jq empty "$$spec"; \
	done
	@bash build/check.sh
host-tools:
	@bash "$(ROOT)/build/host-tools.sh"
build-config:
	@bash "$(ROOT)/build/package.sh" --config
sdk: $(SDK)/.ready
$(SDK)/.ready: $(SDK_INPUTS) $(ROOT)/build/sdk.sh $(ROOT)/Makefile | check-tools host-tools
	@bash "$(ROOT)/build/sdk.sh"
	@touch "$@"
clean:
	@echo 'Удаляйте нужные каталоги кэша и out явно, общая очистка отключена'

# Сначала завершить сборку даже при запуске make с несколькими заданиями
repository: all
	+$(MAKE) publish

# Подписать уже собранные архивы без повторной сборки пакетов
publish: $(REPOSITORY_TOOL)
	@bash "$(ROOT)/build/repository.sh" $(foreach archive,$(PACKAGE_FILES),"$(archive)")

check-signing: $(REPOSITORY_TOOL)
	@bash "$(ROOT)/build/repository-test.sh"

signing-key: $(REPOSITORY_TOOL)
	@"$(REPOSITORY_TOOL)" key "$(SIGNING_PUBLIC_KEY)"

$(REPOSITORY_TOOL): $(ROOT)/build/repository.c
	@mkdir -p "$(@D)"
	$(REPOSITORY_CC) -std=c11 -O2 -Wall -Wextra -Werror -Wconversion -Wshadow \
		-o "$@.new" "$<" -lcrypto
	@mv "$@.new" "$@"

define package_rule
$(1): $(BUILD_ROOT)/$(1)/.built
	@if ! bash "$(ROOT)/build/package.sh" --verify "$(1)"; then \
		$(MAKE) --no-print-directory FORCE_PACKAGE_BUILD=1 \
			"$(BUILD_ROOT)/$(1)/.built"; \
		bash "$(ROOT)/build/package.sh" --verify "$(1)"; \
	fi
$(BUILD_ROOT)/$(1)/.built: $(if $(FORCE_PACKAGE_BUILD),force-package,) | $(SDK)/.ready host-tools build-config
	@mkdir -p "$(BUILD_ROOT)/$(1)"
	@bash "$(ROOT)/build/package.sh" "$(1)"
	@touch "$$@"
endef
$(foreach package,$(filter-out dos-launcher,$(PACKAGES)),$(eval $(call package_rule,$(package))))

# Лаунчер DOS использует готовый Qt и собственную проверку архитектуры
dos-launcher: $(BUILD_ROOT)/dos-launcher/.built
	@if ! bash "$(ROOT)/build/package.sh" --verify dos-launcher; then \
		$(MAKE) --no-print-directory FORCE_PACKAGE_BUILD=1 \
			"$(BUILD_ROOT)/dos-launcher/.built"; \
		bash "$(ROOT)/build/package.sh" --verify dos-launcher; \
	fi
$(BUILD_ROOT)/dos-launcher/.built: $(if $(FORCE_PACKAGE_BUILD),force-package,) | qt6-base qt6-wayland build-config
	@bash "$(ROOT)/build/package.sh" --start dos-launcher
	@rm -rf "$(BUILD_ROOT)/dos-launcher/payload"
	python3 "$(ROOT)/pkgs/dos-launcher/build.py" --arch $(if $(filter aarch64,$(TARGET_ARCH)),arm64,amd64) --out "$(OUT)"
	@bash "$(ROOT)/build/package.sh" --record dos-launcher
	@touch "$@"
include $(ROOT)/build/dependencies.mk

# Нативные приложения используют тот же открытый SDK, что и пакетные рецепты
.PHONY: native native-libs native-services
ifeq ($(TARGET_ARCH),x86_64)
native: native-services
native-services: sdk
	+$(MAKE) -C "$(SDK)/apps/synlibc" NATIVE_OUT="$(BUILD_ROOT)/native-services" native-system native-tests
endif
native-libs: sdk
	+$(MAKE) -C "$(SDK)/apps/synlibc" -j"$(JOBS)"
	+$(MAKE) -C "$(SDK)/apps/libs" -j"$(JOBS)"
# ramroot из init/ использует заголовки и статическую библиотеку zlib
ifneq ($(filter all init/,$(or $(APPS),all)),)
native: zlib
endif
native: native-libs
	+flock "$(SDK)/native.lock" $(MAKE) -C "$(SDK)/apps/apps" -j"$(JOBS)" $(APPS)
