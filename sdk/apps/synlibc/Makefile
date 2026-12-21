CC ?= gcc
AR ?= ar
NASM ?= nasm
CFLAGS := -O2 -std=gnu11 -ffreestanding -fno-stack-protector -fno-pie -Wall -Wextra -MMD -MP
CPPFLAGS := -nostdinc -Iinclude -I../../include
LEGACY_C := synlibc synapi net vgpu string posix mem ini
ifneq ($(filter arm64 aarch64,$(ARCH)),)
ARM64_CC ?= clang
CC := $(ARM64_CC) --target=aarch64-linux-musl
AR := llvm-ar
TRANSPORT := obj/start-aarch64.o
else
CFLAGS += -mno-red-zone
TRANSPORT := obj/syscall.o obj/crt0.o
endif
LEGACY_OBJ := $(addprefix obj/,$(addsuffix .o,$(LEGACY_C))) $(TRANSPORT)
.PHONY: all clean
all: libsyn.a synlibc.a ../apps/synlibc.a
libsyn.a: obj/orbit.o obj/inference.o
	$(AR) rcs $@ $^
synlibc.a: $(LEGACY_OBJ) obj/orbit.o obj/inference.o
	$(AR) rcs $@ $^
../apps/synlibc.a: synlibc.a
	cp $< $@
obj/inference.o: override CFLAGS += -O3
obj/%.o: %.c
	mkdir -p obj
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@
obj/%.o: %.S
	mkdir -p obj
	$(CC) -c $< -o $@
obj/%.o: %.asm
	mkdir -p obj
	$(NASM) -f elf64 $< -o $@
clean:
	rm -rf obj libsyn.a synlibc.a ../apps/synlibc.a
-include $(wildcard obj/*.d)

# Самостоятельная консоль AMD64. В образ не попадают musl и POSIX-обёртки.
NATIVE_OUT ?= obj/native
NATIVE_FLAGS := $(CFLAGS) $(CPPFLAGS) -DSYN_NATIVE_CONSOLE -ffunction-sections -fdata-sections
NATIVE_LIB := $(addprefix $(NATIVE_OUT)/,crt0.o syscall.o synapi.o string.o)
.PHONY: native-console
native-console: $(NATIVE_OUT)/syninit $(NATIVE_OUT)/synsh
$(NATIVE_OUT)/%.o: %.asm
	mkdir -p $(@D)
	$(NASM) -f elf64 $< -o $@
$(NATIVE_OUT)/%.o: %.c
	mkdir -p $(@D)
	$(CC) $(NATIVE_FLAGS) -c $< -o $@
$(NATIVE_OUT)/syninit: ../apps/init/init.c $(NATIVE_LIB)
	$(CC) $(NATIVE_FLAGS) -nostdlib -static -no-pie -Wl,--gc-sections,-z,noexecstack $< $(NATIVE_LIB) -o $@
$(NATIVE_OUT)/synsh: ../apps/sh/sh.c $(NATIVE_LIB)
	$(CC) $(NATIVE_FLAGS) -nostdlib -static -no-pie -Wl,--gc-sections,-z,noexecstack $< $(NATIVE_LIB) -o $@
-include $(wildcard $(NATIVE_OUT)/*.d)

.PHONY: native-qga
native-qga: $(NATIVE_OUT)/qemu-ga
$(NATIVE_OUT)/json.o: ../apps/qemu-ga/json.c
	mkdir -p $(@D)
	$(CC) $(NATIVE_FLAGS) -c $< -o $@
$(NATIVE_OUT)/qemu-ga: ../apps/qemu-ga/qemu-ga.c $(NATIVE_LIB) $(NATIVE_OUT)/json.o
	$(CC) $(NATIVE_FLAGS) -nostdlib -static -no-pie -Wl,--gc-sections,-z,noexecstack $< $(NATIVE_LIB) $(NATIVE_OUT)/json.o -o $@

.PHONY: native-cloud
native-cloud: $(NATIVE_OUT)/cloud-init
$(NATIVE_OUT)/cloud-init: ../apps/cloud-init/cloud-init.c $(NATIVE_LIB)
	$(CC) $(NATIVE_FLAGS) -nostdlib -static -no-pie -Wl,--gc-sections,-z,noexecstack $< $(NATIVE_LIB) -o $@

.PHONY: native-stats native-system
native-system: native-console native-cloud native-qga native-stats
native-stats: $(NATIVE_OUT)/stats
$(NATIVE_OUT)/stats: ../apps/monitoring/main.c $(NATIVE_LIB)
	$(CC) $(NATIVE_FLAGS) -nostdlib -static -no-pie -Wl,--gc-sections,-z,noexecstack $< $(NATIVE_LIB) -o $@

native-system: $(NATIVE_OUT)/netstat $(NATIVE_OUT)/top $(NATIVE_OUT)/synfetch
$(NATIVE_OUT)/top: ../apps/top/top.c $(NATIVE_LIB)
	$(CC) $(NATIVE_FLAGS) -nostdlib -static -no-pie -Wl,--gc-sections,-z,noexecstack $< $(NATIVE_LIB) -o $@
$(NATIVE_OUT)/synfetch: ../apps/synfetch/main.c $(NATIVE_LIB)
	$(CC) $(NATIVE_FLAGS) -nostdlib -static -no-pie -Wl,--gc-sections,-z,noexecstack $< $(NATIVE_LIB) -o $@
$(NATIVE_OUT)/netstat: ../apps/netstat/netstat.c $(NATIVE_LIB)
	$(CC) $(NATIVE_FLAGS) -nostdlib -static -no-pie -Wl,--gc-sections,-z,noexecstack $< $(NATIVE_LIB) -o $@

.PHONY: native-tests
native-tests: $(NATIVE_OUT)/synapi-test
$(NATIVE_OUT)/synapi-test: ../apps/tests/main.c $(NATIVE_LIB)
	$(CC) $(NATIVE_FLAGS) -nostdlib -static -no-pie -Wl,--gc-sections,-z,noexecstack $< $(NATIVE_LIB) -o $@
