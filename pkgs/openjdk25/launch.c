// launch.c: запуск выбранного инструмента OpenJDK 25
// Copyright (c) 2021-2026 Елчинян Арен Артурович
// Архитектура: x86_64, ABI Linux и musl
// Подсистема: пакет OpenJDK 25
// Статус доступа: общедоступный
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

#ifdef JAVA_REAL
// Сохранить резервный режим на старых ядрах без dual-stack TCP или UDP
static int supports_dual_stack(int type) {
    int fd = socket(AF_INET6, type | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return 0;
    }

    int only = 1;
    socklen_t size = sizeof(only);
    int available = getsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &only, &size) == 0 &&
        size == sizeof(only) && only == 0;
    close(fd);
    return available;
}

// Проверить явный выбор семейства сокетов, пользовательский параметр имеет приоритет
static int prefer_ipv4_configured(int argc, char **argv) {
    const char *prefix = "-Djava.net.preferIPv4Stack=";
    size_t length = strlen(prefix);

    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], prefix, length) == 0) {
            return 1;
        }
    }

    return 0;
}
#endif

// Передать исходные аргументы инструменту по его пути внутри JDK
int main(int argc, char **argv) {
#ifdef JAVA_REAL
    if (argc < 1) {
        return 127;
    }

    char **args = calloc((size_t)argc + 2U, sizeof(*args));

    if (args == NULL) {
        perror("calloc");
        return 127;
    }

    size_t n = 0;
    args[n++] = argv[0];

    if (!prefer_ipv4_configured(argc, argv) &&
        (!supports_dual_stack(SOCK_STREAM) || !supports_dual_stack(SOCK_DGRAM))) {
        args[n++] = "-Djava.net.preferIPv4Stack=true";
    }

    for (int i = 1; i < argc; i++) {
        args[n++] = argv[i];
    }

    execv(JAVA_REAL, args);
    perror(JAVA_REAL);
    free(args);
    return 127;
#else
    (void)argc;
    argv[0] = JAVA_TOOL;
    execv(JAVA_TOOL, argv);
    perror(JAVA_TOOL);
    return 127;
#endif
}
