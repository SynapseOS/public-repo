// netstat.c: Просмотр сетевых интерфейсов
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: SynAPI или Linux (ELF64)
//
// Получение адресов и состояния устройств через SynAPI
// Подсистема: пользовательские системные утилиты
// Первое изменение в истории Git: 11.10.2026
// Последнее изменение: 21.12.2026
// Доступ: общедоступный

#ifdef SYN_NATIVE_CONSOLE
#include <synlibc.h>

int main(void) {
    struct syn_netdev_info_v1 items[SYN_NETDEV_LIST_MAX];
    int count = syn_netdev_list(items, SYN_NETDEV_LIST_MAX);
    if (count < 0) {
        syn_write_text("Network snapshot unavailable\n");
        return 1;
    }
    for (int pos = 0; pos < count; ++pos) {
        struct syn_netdev_info_v1 dev = items[pos];
        syn_write_text(dev.name);
        syn_write_text(dev.link_up ? " up mtu=" : " down mtu=");
        syn_write_u64(dev.mtu);
        syn_write_text(" rx_bytes=");
        syn_write_u64(dev.rx_bytes);
        syn_write_text(" tx_bytes=");
        syn_write_u64(dev.tx_bytes);
        syn_write_text("\n");
    }
    syn_write_text("interfaces=");
    syn_write_u64(count);
    syn_write_text("\n");
    return 0;
}

#else
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    int listeners = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-l")) {
            listeners = 1;
        } else if (strcmp(argv[i], "-a") && strcmp(argv[i], "-n")) {
            fprintf(stderr, "usage: netstat [-l] [-n]\n");
            return 1;
        }
    }

    FILE *file = fopen("/dev/netstat", "r");
    if (!file) {
        perror("netstat: /dev/netstat");
        return 1;
    }

    char *line = NULL;
    size_t capacity = 0;
    int first = 1;
    while (getline(&line, &capacity, file) >= 0) {
        if (first || !listeners || strstr(line, "\tLISTEN\n") ||
            strstr(line, "\tUNCONN\n")) {
            fputs(line, stdout);
        }
        first = 0;
    }

    int error = ferror(file);
    free(line);
    fclose(file);
    if (error) {
        perror("netstat: read");
        return 1;
    }
    return 0;
}

#endif
