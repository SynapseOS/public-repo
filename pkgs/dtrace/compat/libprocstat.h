// libprocstat.h: Сведения о процессах, необходимые libproc и librtld_db
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_LIBPROCSTAT_H
#define SYN_DTRACE_LIBPROCSTAT_H
#include <sys/types.h>
#include <stdint.h>
#include <limits.h>

#define KERN_PROC_PID 1
#define KVME_TYPE_VNODE 1
#define KVME_PROT_READ 1
#define KVME_PROT_WRITE 2
#define KVME_PROT_EXEC 4

struct procstat {
    pid_t pid;
};

struct kinfo_proc {
    pid_t ki_pid;
};

struct kinfo_vmentry {
    uint64_t kve_start;
    uint64_t kve_end;
    uint64_t kve_offset;
    uint64_t kve_vn_fileid;
    int kve_type;
    int kve_protection;
    char kve_path[PATH_MAX];
};

#ifndef _SYS_ELF_GENERIC_H_
typedef struct {
    uint64_t a_type;
    union {
        uint64_t a_val;
        void *a_ptr;
        void (*a_fcn)(void);
    } a_un;
} Elf_Auxinfo;
#endif

struct procstat *procstat_open_sysctl(void);
void procstat_close(struct procstat *ps);
struct kinfo_proc *procstat_getprocs(struct procstat *ps, int what, pid_t pid, int *count);
void procstat_freeprocs(struct procstat *ps, struct kinfo_proc *kp);
int procstat_getpathname(struct procstat *ps, struct kinfo_proc *kp, char *path, size_t size);
struct kinfo_vmentry *procstat_getvmmap(struct procstat *ps, struct kinfo_proc *kp, int *count);
void procstat_freevmmap(struct procstat *ps, struct kinfo_vmentry *kve);
Elf_Auxinfo *procstat_getauxv(struct procstat *ps, struct kinfo_proc *kp, int *count);
void procstat_freeauxv(struct procstat *ps, Elf_Auxinfo *auxv);
#endif
