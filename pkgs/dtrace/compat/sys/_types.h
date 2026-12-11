// _types.h: Целочисленные типы FreeBSD для userspace DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#ifndef SYN_DTRACE_SYS__TYPES_H
#define SYN_DTRACE_SYS__TYPES_H
#include <stdint.h>
#include <stddef.h>
typedef int8_t __int8_t;
typedef uint8_t __uint8_t;
typedef int16_t __int16_t;
typedef uint16_t __uint16_t;
typedef int32_t __int32_t;
typedef uint32_t __uint32_t;
typedef int64_t __int64_t;
typedef uint64_t __uint64_t;
typedef intptr_t __intptr_t;
typedef uintptr_t __uintptr_t;
typedef unsigned long __size_t;
typedef long __ssize_t;
typedef long __off_t;
typedef int __pid_t;
typedef unsigned int __uid_t;
typedef unsigned int __gid_t;
#endif
