// xo_config.h: Настройки libxo для встроенной сборки DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_XO_CONFIG_H
#define SYN_DTRACE_XO_CONFIG_H
#define LIBXO_VERSION "1.6.0"
#define LIBXO_VERSION_EXTRA ""
#define LIBXO_VERSION_NUMBER 10600
#define LIBXO_VERSION_STRING "10600"
#define HAVE_THREAD_LOCAL 1
#define HAVE_DLFCN_H 1
#define HAVE_GCC 1
#define HAVE_PRINTFLIKE 1
#define HAVE_DECL___ISTHREADED 0
#define HAVE___FLBF 0
#endif
