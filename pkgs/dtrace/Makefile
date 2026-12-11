# Makefile: Сборка DTrace и libdtrace из FreeBSD
# Автор: Елчинян Арен Артурович, 2026
# Подсистема: динамическая трассировка
# Первое и последнее изменение: 10.12.2026
# Доступ: общедоступный
.DEFAULT_GOAL := all
BISON ?= /media/aren/data-512-netac/SynapseOS/work/dtrace-tools/root/usr/bin/bison
BISON_PKGDATADIR ?= /media/aren/data-512-netac/SynapseOS/work/dtrace-tools/root/usr/share/bison
export BISON_PKGDATADIR
M4 ?= /media/aren/data-512-netac/SynapseOS/work/dtrace-tools/root/usr/bin/m4
export M4
FLEX ?= /media/aren/data-512-netac/SynapseOS/work/dtrace-tools/root/usr/bin/flex
BUILD ?= build
UPSTREAM := upstream
CPPFLAGS += -D_GNU_SOURCE -DNANOSEC=1000000000 -DIN_BASE -DSKIP_SPL_SYS_CONDVAR_H -DHAVE_ISSETUGID \
	-D__FreeBSD__=1 -DSYNAPSE_DTRACE=1 -DMAXCPU=256 -DCTF_OLD_VERSIONS -DXO_ENCODERDIR=\"/usr/lib/libxo/encoder\" \
	-include compat/dtrace_base.h \
	-Icompat -I$(UPSTREAM)/sys/contrib/lib/libspl/include -I$(UPSTREAM)/sys/contrib/lib/libspl/include/os/freebsd \
	-I$(UPSTREAM)/lib/libdtrace/common -I$(UPSTREAM)/lib/lib/libproc -I$(UPSTREAM)/lib/lib/librtld_db \
	-I$(UPSTREAM)/lib/libctf/common -I$(UPSTREAM)/common/ctf -I$(UPSTREAM)/contrib-libxo \
	-I$(UPSTREAM)/sys/cddl/contrib/opensolaris/uts/common \
	-I$(UPSTREAM)/sys/cddl/contrib/opensolaris/uts/intel -I$(UPSTREAM)/cddl-lib/libdtrace \
	-I$(UPSTREAM)/sys/cddl/compat/opensolaris -I$(UPSTREAM)/cddl-compat/opensolaris/include \
	-I$(UPSTREAM)/sys/cddl/contrib/opensolaris/common/ctf -I$(UPSTREAM)/sys/cddl/dev/kinst \
	-I$(UPSTREAM)/sys/cddl/dev/x86 -I$(UPSTREAM)/elftoolchain/common \
	-I$(UPSTREAM)/elftoolchain/libelf -I$(BUILD)
CFLAGS += -O2 -g -fno-strict-aliasing
ZLIB_CPPFLAGS ?=
CPPFLAGS += $(ZLIB_CPPFLAGS)
COMMON_NAMES := dt_aggregate dt_as dt_buf dt_cc dt_cg dt_consume dt_decl dt_dis dt_dof dt_error dt_handle \
	dt_ident dt_inttab dt_link dt_list dt_map dt_module dt_open dt_options dt_parser dt_pcb dt_pid dt_pq \
	dt_pragma dt_print dt_printf dt_proc dt_program dt_provider dt_regset dt_string dt_strtab dt_subr dt_sugar \
	dt_work dt_xlator
COMMON_SRC := $(addprefix $(UPSTREAM)/lib/libdtrace/common/,$(addsuffix .c,$(COMMON_NAMES)))
X86_SRC := $(UPSTREAM)/lib/libdtrace/i386/dt_isadep.c $(UPSTREAM)/sys/cddl/dev/x86/dis_tables.c \
	$(UPSTREAM)/sys/cddl/dev/x86/instr_size.c $(UPSTREAM)/lib/libgen/common/gmatch.c
CTF_NAMES := ctf_create ctf_decl ctf_error ctf_hash ctf_labels ctf_lookup ctf_open ctf_types ctf_util
CTF_SRC := $(addprefix $(UPSTREAM)/common/ctf/,$(addsuffix .c,$(CTF_NAMES))) \
	$(UPSTREAM)/lib/libctf/common/ctf_lib.c $(UPSTREAM)/lib/libctf/common/ctf_subr.c
SPL_SRC := $(UPSTREAM)/sys/contrib/lib/libspl/assert.c $(UPSTREAM)/sys/contrib/lib/libspl/backtrace.c \
	$(UPSTREAM)/sys/contrib/lib/libspl/strlcat.c $(UPSTREAM)/sys/contrib/lib/libspl/strlcpy.c
PROC_SRC := $(UPSTREAM)/lib/lib/libproc/proc_bkpt.c $(UPSTREAM)/lib/lib/libproc/proc_create.c \
	$(UPSTREAM)/lib/lib/libproc/proc_regs.c $(UPSTREAM)/lib/lib/libproc/proc_sym.c \
	$(UPSTREAM)/lib/lib/libproc/proc_rtld.c $(UPSTREAM)/lib/lib/libproc/proc_util.c \
	$(UPSTREAM)/lib/lib/librtld_db/rtld_db.c
XO_SRC := $(UPSTREAM)/contrib-libxo/libxo/libxo.c $(UPSTREAM)/contrib-libxo/libxo/xo_encoder.c \
	$(UPSTREAM)/contrib-libxo/libxo/xo_syslog.c
ELF_NAMES := elf elf_begin elf_cntl elf_end elf_errmsg elf_errno elf_data elf_fill elf_flag elf_getarhdr \
	elf_getarsym elf_getbase elf_getident elf_hash elf_kind elf_memory elf_next elf_open elf_rand elf_rawfile \
	elf_phnum elf_shnum elf_shstrndx elf_scn elf_strptr elf_update elf_version gelf_cap gelf_checksum gelf_dyn \
	gelf_ehdr gelf_getclass gelf_fsize gelf_mips64el gelf_move gelf_phdr gelf_rel gelf_rela gelf_shdr gelf_sym \
	gelf_syminfo gelf_symshndx gelf_xlate libelf_align libelf_allocate libelf_ar libelf_ar_util libelf_checksum \
	libelf_data libelf_ehdr libelf_elfmachine libelf_extended libelf_memory libelf_open libelf_phdr libelf_shdr \
	libelf_xlate
ELF_SRC := $(addprefix $(UPSTREAM)/elftoolchain/libelf/,$(addsuffix .c,$(ELF_NAMES))) \
	$(BUILD)/libelf_fsize.c $(BUILD)/libelf_msize.c $(BUILD)/libelf_convert.c
SRC := $(COMMON_SRC) $(X86_SRC) $(CTF_SRC) $(SPL_SRC) $(PROC_SRC) $(XO_SRC) $(ELF_SRC) \
	compat/sysctl.c compat/linker.c compat/netdb.c compat/ptrace.c compat/procstat.c compat/libutil.c \
	compat/sig2str.c $(BUILD)/dt_grammar.c $(BUILD)/dt_lex.c $(BUILD)/dt_names.c $(BUILD)/dt_errtags.c
OBJ := $(patsubst %.c,$(BUILD)/%.o,$(SRC))
ELF_OBJ := $(patsubst %.c,$(BUILD)/%.o,$(ELF_SRC))
$(ELF_OBJ): $(BUILD)/native-elf-format.h
$(OBJ): $(BUILD)/dt_grammar.h
.PHONY: all lib cmd drti clean
all: lib cmd drti
lib: $(BUILD)/libdtrace.a
cmd: $(BUILD)/dtrace
drti: $(BUILD)/upstream/lib/libdtrace/common/drti.o
$(BUILD)/libdtrace.a: $(OBJ)
	mkdir -p $(@D)
	$(AR) rcs $@ $^
LIBS ?= -lelf -lz -lpthread -lstdc++
$(BUILD)/dtrace: $(UPSTREAM)/cmd/dtrace/dtrace.c compat/dtrace_cmd.c $(BUILD)/libdtrace.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ $(LIBS) -o $@
$(BUILD)/libelf_fsize.c: $(UPSTREAM)/elftoolchain/libelf/libelf_fsize.m4 $(UPSTREAM)/elftoolchain/libelf/elf_types.m4
	mkdir -p $(@D)
	$(M4) -D SRCDIR=$(UPSTREAM)/elftoolchain/libelf $< > $@
$(BUILD)/libelf_msize.c: $(UPSTREAM)/elftoolchain/libelf/libelf_msize.m4 $(UPSTREAM)/elftoolchain/libelf/elf_types.m4
	mkdir -p $(@D)
	$(M4) -D SRCDIR=$(UPSTREAM)/elftoolchain/libelf $< > $@
$(BUILD)/libelf_convert.c: $(UPSTREAM)/elftoolchain/libelf/libelf_convert.m4 $(UPSTREAM)/elftoolchain/libelf/elf_types.m4
	mkdir -p $(@D)
	$(M4) -D SRCDIR=$(UPSTREAM)/elftoolchain/libelf $< > $@
$(BUILD)/native-elf-format.h: $(UPSTREAM)/elftoolchain/common/native-elf-format
	mkdir -p $(@D)
	sh $< > $@
$(BUILD)/dt_grammar.c $(BUILD)/dt_grammar.h &: $(UPSTREAM)/lib/libdtrace/common/dt_grammar.y
	mkdir -p $(@D)
	$(BISON) -d -t -o $(BUILD)/dt_grammar.c $<
$(BUILD)/dt_lex.c: $(UPSTREAM)/lib/libdtrace/common/dt_lex.l $(BUILD)/dt_grammar.h
	$(FLEX) -o $@ $<
$(BUILD)/dt_names.c: $(UPSTREAM)/sys/cddl/contrib/opensolaris/uts/common/sys/dtrace.h
	sh $(UPSTREAM)/lib/libdtrace/common/mknames.sh < $< > $@
$(BUILD)/dt_errtags.c: $(UPSTREAM)/lib/libdtrace/common/dt_errtags.h
	sh $(UPSTREAM)/lib/libdtrace/common/mkerrtags.sh < $< > $@
$(BUILD)/%.o: %.c
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
clean:
	rm -rf $(BUILD)
