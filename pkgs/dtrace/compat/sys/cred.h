// cred.h: Минимальные сведения о привилегиях для userspace DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_SYS_CRED_H
#define SYN_DTRACE_SYS_CRED_H
struct ucred;
typedef struct ucred cred_t;
#endif
