// sig2str.c: Имена сигналов для процессного интерфейса DTrace
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#include <signal.h>
#include <stdio.h>
#include <string.h>

int sig2str(int signo, char *str) {
    static const char *const names[] = {
        NULL, "HUP", "INT", "QUIT", "ILL", "TRAP", "ABRT", "BUS",
        "FPE", "KILL", "USR1", "SEGV", "USR2", "PIPE", "ALRM", "TERM",
        "STKFLT", "CHLD", "CONT", "STOP", "TSTP", "TTIN", "TTOU", "URG",
        "XCPU", "XFSZ", "VTALRM", "PROF", "WINCH", "IO", "PWR", "SYS"
    };
    const char *name;

    if (str == NULL || signo <= 0 || signo >= (int)(sizeof(names) / sizeof(names[0]))) {
        return -1;
    }

    name = names[signo];

    if (name == NULL) {
        return -1;
    }

    strcpy(str, name);
    return 0;
}
