// launch.c: запуск выбранного инструмента OpenJDK 25
// Copyright (c) 2021-2026 Елчинян Арен Артурович
// Архитектура: x86_64, ABI Linux и musl
// Подсистема: пакет OpenJDK 25
// Статус доступа: общедоступный
#include <stdio.h>
#include <unistd.h>

// Передать исходные аргументы инструменту по его пути внутри JDK
int main(int argc, char **argv) {
    (void)argc;

    argv[0] = JAVA_TOOL;
    execv(JAVA_TOOL, argv);
    perror(JAVA_TOOL);
    return 127;
}
