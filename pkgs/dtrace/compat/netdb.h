// netdb.h: Подключение сетевых адресов для форматирования DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_NETDB_H
#define SYN_DTRACE_NETDB_H
#include_next <netdb.h>
struct hostent *getipnodebyaddr(const void *, size_t, int, int *);
#endif
