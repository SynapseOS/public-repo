// sysctl.c: Запросы состояния системы для libdtrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое изменение: 10.12.2026
// Последнее изменение: 10.12.2026
// Доступ: общедоступный
#include <sys/sysctl.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

int sysctlbyname(const char *name, void *oldp, size_t *oldlen, void *newp, size_t newlen) {
    if (name == NULL || oldlen == NULL || newp != NULL || newlen != 0) {
        errno = EINVAL;
        return -1;
    }

    if (strcmp(name, "kern.smp.maxid") == 0) {
        long cpus = sysconf(_SC_NPROCESSORS_CONF);
        unsigned int maxid = cpus > 1 ? (unsigned int)(cpus - 1) : 0;

        if (oldp != NULL) {
            if (*oldlen < sizeof(maxid)) {
                *oldlen = sizeof(maxid);
                errno = ENOMEM;
                return -1;
            }

            memcpy(oldp, &maxid, sizeof(maxid));
        }

        *oldlen = sizeof(maxid);
        return 0;
    }

    errno = ENOENT;
    return -1;
}
