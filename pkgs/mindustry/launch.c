/*
    launch.c: Запуск сервера и графического клиента Mindustry
    Автор: Елчинян Арен Артурович 2026
    Архитектура: x86_64, ABI: Linux (ELF64), musl

    Описание: Передача запуска клиенту или серверу Mindustry
    Подсистема: пакет Mindustry
    Первое изменение: 17.10.2026
    Последнее изменение: 27.11.2026
*/

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#ifndef MINDUSTRY_SERVER
#define MINDUSTRY_SERVER 1
#endif

// Передать запуск менеджеру версий Mindustry
int main(int argc, char **argv) {
	char **args = calloc((size_t)argc + 3, sizeof(*args));
	if (args == NULL) {
		perror("Mindustry: calloc");
		return 1;
	}
	args[0] = "/bin/lua";
	args[1] = "/usr/libexec/mindustry/launcher.lua";
	args[2] = MINDUSTRY_SERVER ? "server" : "client";
	for (int i = 1; i < argc; i++) {
		args[i + 2] = argv[i];
	}
	execv(args[0], args);
	perror("Mindustry: lua");
	free(args);
	return 1;
}
