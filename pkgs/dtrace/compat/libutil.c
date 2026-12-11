// libutil.c: Совместимость kinfo_getvmmap через procfs
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#include <libutil.h>
#include <stdlib.h>

struct kinfo_vmentry *kinfo_getvmmap(pid_t pid, int *count) {
    struct procstat *ps;
    struct kinfo_proc *kp;
    struct kinfo_vmentry *map;

    ps = procstat_open_sysctl();

    if (ps == NULL) {
        return NULL;
    }

    kp = procstat_getprocs(ps, KERN_PROC_PID, pid, count);

    if (kp == NULL) {
        procstat_close(ps);
        return NULL;
    }

    map = procstat_getvmmap(ps, kp, count);
    procstat_freeprocs(ps, kp);
    procstat_close(ps);
    return map;
}
