// ptrace.c: Реализация запросов libproc через Linux ptrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#include <sys/ptrace.h>
#include <sys/user.h>
#include <errno.h>
#include <string.h>

#undef ptrace

// Прочитать или записать память процесса без выхода за границы машинного слова
static int syn_ptrace_io(pid_t pid, struct ptrace_io_desc *io) {
    size_t done;
    size_t word_size;

    if (io == NULL || io->piod_addr == NULL) {
        errno = EINVAL;
        return -1;
    }

    done = 0;
    word_size = sizeof(unsigned long);

    while (done < io->piod_len) {
        uintptr_t address;
        size_t shift;
        size_t chunk;
        unsigned long word;
        unsigned char *bytes;
        unsigned char *target;
        long result;

        address = (uintptr_t)io->piod_offs + done;
        shift = address % word_size;
        address -= shift;
        chunk = word_size - shift;

        if (chunk > io->piod_len - done) {
            chunk = io->piod_len - done;
        }

        errno = 0;
        result = ptrace(PTRACE_PEEKDATA, pid, (void *)address, NULL);
        word = (unsigned long)result;

        if (result == -1 && errno != 0) {
            io->piod_len = done;
            return -1;
        }

        bytes = (unsigned char *)&word;
        target = (unsigned char *)io->piod_addr + done;

        if (io->piod_op == PIOD_READ_D || io->piod_op == PIOD_READ_I) {
            memcpy(target, bytes + shift, chunk);
        } else if (io->piod_op == PIOD_WRITE_D || io->piod_op == PIOD_WRITE_I) {
            memcpy(bytes + shift, target, chunk);

            if (ptrace(PTRACE_POKEDATA, pid, (void *)address, (void *)word) < 0) {
                io->piod_len = done;
                return -1;
            }
        } else {
            errno = EINVAL;
            io->piod_len = done;
            return -1;
        }

        done += chunk;
    }

    return 0;
}

// Преобразовать запросы FreeBSD, сохранив родную реализацию остальных запросов
long syn_ptrace(int request, pid_t pid, void *addr, void *data) {
    if (request == PT_IO) {
        return syn_ptrace_io(pid, addr);
    }

    if (request == PT_GETREGS || request == PT_SETREGS) {
        struct user_regs_struct native;
        struct reg *regs;
        int operation;

        if (addr == NULL) {
            errno = EINVAL;
            return -1;
        }

        regs = addr;
        operation = request == PT_GETREGS ? PTRACE_GETREGS : PTRACE_SETREGS;

        if (request == PT_SETREGS) {
            memset(&native, 0, sizeof(native));
            native.r15 = regs->r_r15;
            native.r14 = regs->r_r14;
            native.r13 = regs->r_r13;
            native.r12 = regs->r_r12;
            native.r11 = regs->r_r11;
            native.r10 = regs->r_r10;
            native.r9 = regs->r_r9;
            native.r8 = regs->r_r8;
            native.rdi = regs->r_rdi;
            native.rsi = regs->r_rsi;
            native.rbp = regs->r_rbp;
            native.rbx = regs->r_rbx;
            native.rdx = regs->r_rdx;
            native.rcx = regs->r_rcx;
            native.rax = regs->r_rax;
            native.rip = regs->r_rip;
            native.cs = regs->r_cs;
            native.eflags = regs->r_rflags;
            native.rsp = regs->r_rsp;
            native.ss = regs->r_ss;
            native.fs = regs->r_fs;
            native.gs = regs->r_gs;
            native.es = regs->r_es;
            native.ds = regs->r_ds;
        }

        if (ptrace(operation, pid, NULL, &native) < 0) {
            return -1;
        }

        if (request == PT_GETREGS) {
            memset(regs, 0, sizeof(*regs));
            regs->r_r15 = native.r15;
            regs->r_r14 = native.r14;
            regs->r_r13 = native.r13;
            regs->r_r12 = native.r12;
            regs->r_r11 = native.r11;
            regs->r_r10 = native.r10;
            regs->r_r9 = native.r9;
            regs->r_r8 = native.r8;
            regs->r_rdi = native.rdi;
            regs->r_rsi = native.rsi;
            regs->r_rbp = native.rbp;
            regs->r_rbx = native.rbx;
            regs->r_rdx = native.rdx;
            regs->r_rcx = native.rcx;
            regs->r_rax = native.rax;
            regs->r_rip = native.rip;
            regs->r_cs = native.cs;
            regs->r_rflags = native.eflags;
            regs->r_rsp = native.rsp;
            regs->r_ss = native.ss;
            regs->r_fs = native.fs;
            regs->r_gs = native.gs;
            regs->r_es = native.es;
            regs->r_ds = native.ds;
        }

        return 0;
    }

    if (request == PT_LWPINFO) {
        struct ptrace_lwpinfo *info;

        if (addr == NULL) {
            errno = EINVAL;
            return -1;
        }

        info = addr;
        memset(info, 0, sizeof(*info));

        if (ptrace(PTRACE_GETSIGINFO, pid, NULL, &info->pl_siginfo) < 0) {
            return -1;
        }

        info->pl_event = PL_EVENT_SIGNAL;
        info->pl_flags = PL_FLAG_SI;
        return 0;
    }

    return ptrace(request, pid, addr, data);
}
