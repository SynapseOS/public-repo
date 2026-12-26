// launch.c: запуск выбранного инструмента OpenJDK 27
// Автор: Елчинян Арен Артурович, 2026, x86_64, ABI Linux и musl
// Подсистема: пакет OpenJDK 27
// Первое изменение: 20.11.2026, последнее изменение: 20.11.2026
// Статус доступа: общедоступный
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef JAVA_REAL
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

    if (!prefer_ipv4_configured(argc, argv)) {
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
