/*
    dual.c: Транспорт вызовов для однопоточных сетевых утилит
    Автор изменений: Елчинян Арен Артурович, 2026
    Архитектура: AMD64, ABI: SynAPI и POSIX
    Подсистема: пользовательская сеть
    Первое изменение: 21.12.2026
    Последнее изменение: 21.12.2026
    Доступ: общедоступный
*/
#include <errno.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <time.h>
#include <synapse/syn.h>
#include "syscalls.h"

// До инициализации TLS нельзя вызывать libc или обращаться к errno.
static long invoke(long nr, long a, long b, long c, long d, long e, long f)
{
    register long r10 __asm__("r10") = d;
    register long r8 __asm__("r8") = e;
    register long r9 __asm__("r9") = f;
    long ret;
    __asm__ volatile ("syscall" : "=a"(ret) : "a"(nr), "D"(a), "S"(b), "d"(c),
                      "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory", "cc");
    return ret;
}

static int posix_available(void)
{
    static int mode;
    if (!mode)
        mode = invoke(SYS_SYN_FEATURE_QUERY, SYN_FEATURE_POSIX, 0, 0, 0, 0, 0) == 1 ? 1 : -1;
    return mode == 1;
}

long __syn_set_tls(long base)
{
    if (posix_available())
        return invoke(SYS_arch_prctl, 0x1002, base, 0, 0, 0, 0);
    return invoke(SYS_SYN_THREAD_SET_TLS, base, 0, 0, 0, 0, 0);
}

// Внутренние коды ошибок SynAPI отличаются от errno musl.
static long native_result(long result)
{
    switch (result) {
    case -35: return -ENOMSG;
    case -36: return -EIDRM;
    case -37: return -ECHRNG;
    case -38: return -EL2NSYNC;
    case -39: return -EL3HLT;
    case -40: return -EL3RST;
    case -41: return -ELNRNG;
    case -42: return -EUNATCH;
    case -43: return -ENOCSI;
    case -44: return -EL2HLT;
    case -45: return -EDEADLK;
    case -46: return -ENOLCK;
    case -50: return -EBADE;
    case -51: return -EBADR;
    case -52: return -EXFULL;
    case -53: return -ENOANO;
    case -54: return -EBADRQC;
    case -55: return -EBADSLT;
    case -56: return -EDEADLOCK;
    case -57: return -EBFONT;
    case -74: return -EMULTIHOP;
    case -76: return -EDOTDOT;
    case -77: return -EBADMSG;
    case -80: return -ENOTUNIQ;
    case -81: return -EBADFD;
    case -82: return -EREMCHG;
    case -83: return -ELIBACC;
    case -84: return -ELIBBAD;
    case -85: return -ELIBSCN;
    case -86: return -ELIBMAX;
    case -87: return -ELIBEXEC;
    case -88: return -ENOSYS;
    case -90: return -ENOTEMPTY;
    case -91: return -ENAMETOOLONG;
    case -92: return -ELOOP;
    case -106: return -EAFNOSUPPORT;
    case -107: return -EPROTOTYPE;
    case -108: return -ENOTSOCK;
    case -109: return -ENOPROTOOPT;
    case -110: return -ESHUTDOWN;
    case -112: return -EADDRINUSE;
    case -113: return -ECONNABORTED;
    case -114: return -ENETUNREACH;
    case -115: return -ENETDOWN;
    case -116: return -ETIMEDOUT;
    case -117: return -EHOSTDOWN;
    case -118: return -EHOSTUNREACH;
    case -119: return -EINPROGRESS;
    case -120: return -EALREADY;
    case -121: return -EDESTADDRREQ;
    case -122: return -EMSGSIZE;
    case -123: return -EPROTONOSUPPORT;
    case -124: return -ESOCKTNOSUPPORT;
    case -125: return -EADDRNOTAVAIL;
    case -126: return -ENETRESET;
    case -127: return -EISCONN;
    case -128: return -ENOTCONN;
    case -129: return -ETOOMANYREFS;
    case -131: return -EUSERS;
    case -132: return -EDQUOT;
    case -133: return -ESTALE;
    case -134: return -ENOTSUP;
    case -135: return -ENOMEDIUM;
    case -138: return -EILSEQ;
    case -139: return -EOVERFLOW;
    case -140: return -EOWNERDEAD;
    default: return result;
    }
}

static long transfer(long call, long fd, const struct iovec *vec, long count)
{
    long total = 0;
    if (count < 0 || count > 1024 || (count && !vec))
        return -EINVAL;
    for (long i = 0; i < count; ++i) {
        size_t len = vec[i].iov_len;
        if (!len)
            continue;
        if (len > (size_t)(INTPTR_MAX - total))
            return total ? total : -EINVAL;
        long n = invoke(call, fd, (long)vec[i].iov_base, len, 0, 0, 0);
        if (n < 0)
            return total ? total : n;
        total += n;
        if ((size_t)n != len || call == SYS_SYN_VFS_READ)
            break;
    }
    return total;
}

long __syn_dispatch(long nr, long a, long b, long c, long d, long e, long f)
{
    if (nr >= SYS_SYN_OFFSET || posix_available())
        return invoke(nr, a, b, c, d, e, f);
    switch (nr) {
    case SYS_exit:
    case SYS_exit_group: nr = SYS_SYN_PROC_EXIT; break;
    case SYS_getpid: nr = SYS_SYN_PROC_GETPID; break;
    case SYS_getppid: nr = SYS_SYN_PROC_GETPPID; break;
    case SYS_set_tid_address: nr = SYS_SYN_THREAD_GETTID; break;
    case SYS_gettid: nr = SYS_SYN_THREAD_GETTID; break;
    case SYS_close: nr = SYS_SYN_VFS_CLOSE; break;
    case SYS_read: nr = SYS_SYN_VFS_READ; break;
    case SYS_write: nr = SYS_SYN_VFS_WRITE; break;
    case SYS_open: nr = SYS_SYN_VFS_OPEN; break;
    case SYS_openat: nr = SYS_SYN_VFS_OPENAT; break;
    case SYS_lseek: nr = SYS_SYN_VFS_SEEK; break;
    case SYS_getcwd: nr = SYS_SYN_VFS_GETCWD; break;
    case SYS_socket: nr = SYS_SYN_SOCKET_CREATE; break;
    case SYS_bind: nr = SYS_SYN_SOCKET_BIND; break;
    case SYS_connect: nr = SYS_SYN_SOCKET_CONNECT; break;
    case SYS_getsockname: nr = SYS_SYN_SOCKET_GET_NAME; break;
    case SYS_getpeername: nr = SYS_SYN_SOCKET_GET_PEER; break;
    case SYS_sendmsg: nr = SYS_SYN_SOCKET_SEND_MSG; break;
    case SYS_recvmsg: nr = SYS_SYN_SOCKET_RECEIVE_MSG; break;
    case SYS_sendto: nr = SYS_SYN_SOCKET_SEND; break;
    case SYS_recvfrom: nr = SYS_SYN_SOCKET_RECEIVE; break;
    case SYS_setsockopt: nr = SYS_SYN_SOCKET_SET_OPTION; break;
    case SYS_getsockopt: nr = SYS_SYN_SOCKET_GET_OPTION; break;
    case SYS_shutdown: nr = SYS_SYN_SOCKET_SHUTDOWN; break;
    case SYS_readv: return transfer(SYS_SYN_VFS_READ, a, (const void *)b, c);
    case SYS_writev: return transfer(SYS_SYN_VFS_WRITE, a, (const void *)b, c);
    case SYS_brk: return 0;
    case SYS_mmap:
        if (d != (MAP_PRIVATE | MAP_ANONYMOUS) || f != 0)
            return -ENOTSUP;
        a = 0;
        nr = SYS_SYN_MEM_MAP;
        break;
    case SYS_mprotect: nr = SYS_SYN_MEM_PROTECT; break;
    case SYS_munmap: nr = SYS_SYN_MEM_UNMAP; break;
    case SYS_clock_gettime: {
        if (!b || (a != CLOCK_REALTIME && a != CLOCK_MONOTONIC))
            return -EINVAL;
        long stamp = invoke(a == CLOCK_REALTIME ? SYS_SYN_CLOCK_REALTIME : SYS_SYN_CLOCK_MONOTONIC,
                            0, 0, 0, 0, 0, 0);
        if (stamp < 0)
            return stamp;
        long scale = a == CLOCK_REALTIME ? 1000000000 : 1000000;
        struct timespec *time = (void *)b;
        time->tv_sec = stamp / scale;
        time->tv_nsec = (stamp % scale) * (1000000000 / scale);
        return 0;
    }
    default: return -ENOSYS;
    }
    return native_result(invoke(nr, a, b, c, d, e, f));
}


int syn_configure_ipv4(int index, const void *address)
{
    long rc = native_result(invoke(SYS_SYN_NETDEV_SET_IPV4, index, (long)address, 0, 0, 0, 0));
    if (rc < 0)
        errno = -rc;
    return rc;
}
