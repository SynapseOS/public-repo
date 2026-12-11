// linker.c: Переходник списка модулей FreeBSD для сборки libdtrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#include <sys/linker.h>
#include <sys/module.h>
#include <errno.h>

// Встроенное ядро SynapseOS не загружает модули через kldload
int kldload(const char *file) {
    (void)file;
    errno = ENOSYS;
    return -1;
}

int kldnext(int fileid) {
    (void)fileid;
    return 0;
}

int kldstat(int fileid, struct kld_file_stat *stat) {
    (void)fileid;
    (void)stat;
    errno = ENOENT;
    return -1;
}

int kldfirstmod(int fileid) {
    (void)fileid;
    return 0;
}

int modnext(int modid) {
    (void)modid;
    return 0;
}

int modstat(int modid, struct module_stat *stat) {
    (void)modid;
    (void)stat;
    errno = ENOENT;
    return -1;
}

int modfind(const char *name) {
    (void)name;
    errno = ENOENT;
    return -1;
}
