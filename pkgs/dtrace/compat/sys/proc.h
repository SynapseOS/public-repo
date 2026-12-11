// proc.h: Минимальные типы процессов для userspace DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_SYS_PROC_H
#define SYN_DTRACE_SYS_PROC_H
struct proc;
struct thread;
struct proc_handle;
#define ps_prochandle proc_handle
typedef int Lmid_t;
#endif
