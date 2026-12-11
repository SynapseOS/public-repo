// ptrace.h: Соответствие запросов FreeBSD и Linux ABI
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_SYS_PTRACE_H
#define SYN_DTRACE_SYS_PTRACE_H
#include_next <sys/ptrace.h>
#include <machine/reg.h>
#include <signal.h>
#include <stdint.h>

#define PT_TRACE_ME PTRACE_TRACEME
#define PT_ATTACH PTRACE_ATTACH
#define PT_DETACH PTRACE_DETACH
#define PT_CONTINUE PTRACE_CONT
#define PT_STEP PTRACE_SINGLESTEP
#define PT_KILL PTRACE_KILL
#undef PT_GETREGS
#undef PT_SETREGS
#define PT_GETREGS 0x7000
#define PT_SETREGS 0x7001
#define PT_IO 0x7002
#define PT_LWPINFO 0x7003

#define PIOD_READ_D 1
#define PIOD_WRITE_D 2
#define PIOD_READ_I 3
#define PIOD_WRITE_I 4
#define PL_EVENT_SIGNAL 1
#define PL_FLAG_SI 1
#define PL_FLAG_SCE 2
#define PL_FLAG_SCX 4

struct ptrace_io_desc {
    int piod_op;
    void *piod_offs;
    void *piod_addr;
    size_t piod_len;
};

struct ptrace_lwpinfo {
    siginfo_t pl_siginfo;
    int pl_event;
    int pl_flags;
};

long syn_ptrace(int request, pid_t pid, void *addr, void *data);
#define ptrace(request, pid, addr, data) \
    syn_ptrace((request), (pid), (void *)(addr), (void *)(uintptr_t)(data))
#endif
