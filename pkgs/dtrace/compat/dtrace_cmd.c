// dtrace_cmd.c: Файл конфигурации анонимной трассировки SynapseOS
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#include "dtrace_cmd.h"
#include <stddef.h>
char *g_etcfile = "/etc/dtrace.conf";
const char *g_etcbegin = "# vvvv Added by DTrace";
const char *g_etcend = "# ^^^^ Added by DTrace";
const char *g_etc[] = {
    "#",
    "# Anonymous tracing is enabled by this file",
    "# Remove this block with dtrace -A",
    "#",
    NULL
};
