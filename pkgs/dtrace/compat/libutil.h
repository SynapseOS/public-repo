// libutil.h: Получение карты памяти процесса для librtld_db
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_LIBUTIL_H
#define SYN_DTRACE_LIBUTIL_H
#include <libprocstat.h>
struct kinfo_vmentry *kinfo_getvmmap(pid_t pid, int *count);
#endif
