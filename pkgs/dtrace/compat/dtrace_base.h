// dtrace_base.h: Общие макросы компилятора для FreeBSD DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_BASE_H
#define SYN_DTRACE_BASE_H
#include <stdint.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#ifndef off64_t
typedef int64_t off64_t;
#endif
#ifndef __BEGIN_DECLS
#define __BEGIN_DECLS
#define __END_DECLS
#endif
#ifndef __CONCAT
#define __CONCAT_INNER(left, right) left##right
#define __CONCAT(left, right) __CONCAT_INNER(left, right)
#endif
#ifndef __ELF_WORD_SIZE
#define __ELF_WORD_SIZE 64
#endif
#ifndef MAXPHYS
#define MAXPHYS (128 * 1024)
#endif
#ifndef DIOCGMEDIASIZE
#define DIOCGMEDIASIZE _IO(0x12, 114)
#endif
#ifndef O_RDONLY
#define O_RDONLY 0
#endif
#ifndef O_WRONLY
#define O_WRONLY 1
#endif
#ifndef O_RDWR
#define O_RDWR 2
#endif
#ifndef O_CREAT
#define O_CREAT 0x40
#endif
#ifndef O_EXCL
#define O_EXCL 0x80
#endif
#ifndef O_TRUNC
#define O_TRUNC 0x200
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0x800
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC 0x80000
#endif
int open(const char *, int, ...);
#ifndef mmap64
#define mmap64 mmap
#endif
#ifndef __aligned
#define __aligned(value) __attribute__((aligned(value)))
#endif
#ifndef __unused
#define __unused __attribute__((unused))
#endif
#ifndef __DECONST
#define __DECONST(type, value) ((type)(uintptr_t)(value))
#endif
#ifndef SIGTHR
#define SIGTHR SIGUSR2
#endif
#ifndef SIGINFO
#define SIGINFO SIGPWR
#endif
#ifndef SIG2STR_MAX
#define SIG2STR_MAX 16
#endif
int sig2str(int, char *);
#endif
