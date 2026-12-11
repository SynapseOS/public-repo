// ioccom.h: Подключение кодов ioctl FreeBSD для DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_SYS_IOCCOM_H
#define SYN_DTRACE_SYS_IOCCOM_H
#undef IOC_OUT
#undef IOC_IN
#undef IOC_INOUT
#undef _IOC
#undef _IO
#undef _IOR
#undef _IOW
#undef _IOWR
#define ioctl freebsd_ioctl
#include "../../upstream/sys/sys/ioccom.h"
#undef ioctl
#endif
