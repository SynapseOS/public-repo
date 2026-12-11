// netdb.c: Совместимость поиска IPv6-имени для libdtrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#include <netdb.h>

struct hostent *getipnodebyaddr(const void *addr, size_t len, int af, int *error_num) {
    (void)error_num;
    return gethostbyaddr(addr, (socklen_t)len, af);
}
