// elf64.h: Подключение 64-битных определений ELF FreeBSD
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_SYS_ELF64_H
#define SYN_DTRACE_SYS_ELF64_H
#ifndef _ELF_H
#include "../../upstream/sys/sys/elf64.h"
#endif
#if defined(_ELF_H) && !defined(SYN_DTRACE_ELF64_CAP)
#define SYN_DTRACE_ELF64_CAP
typedef struct {
    Elf64_Xword c_tag;
    union {
        Elf64_Xword c_val;
        Elf64_Addr c_ptr;
    } c_un;
} Elf64_Cap;
#endif
#endif
