// elf.h: Типы ELF64 для userspace DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_SYS_ELF_H
#define SYN_DTRACE_SYS_ELF_H
#include <libelf.h>
#include <gelf.h>
typedef GElf_Addr Elf_Addr;
#ifndef EM_AMD64
#define EM_AMD64 EM_X86_64
#endif
#ifndef SHT_SUNW_dof
#define SHT_SUNW_dof 0x6ffffff4UL
#endif
#ifndef roundup2
#define roundup2(value, alignment) (((value) + (alignment) - 1) & ~((alignment) - 1))
#endif
#endif
