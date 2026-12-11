// stat.h: Сохранить поле __unused в struct stat musl
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_SYS_STAT_H
#define SYN_DTRACE_SYS_STAT_H
#undef __unused
#include_next <sys/stat.h>
#define __unused __attribute__((unused))
#endif
