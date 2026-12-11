// alloca.h: Подключение выделения памяти на стеке для DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_ALLOCA_H
#define SYN_DTRACE_ALLOCA_H
#include_next <alloca.h>
#ifndef alloca
#define alloca(size) __builtin_alloca(size)
#endif
#endif
