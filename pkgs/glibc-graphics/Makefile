# Makefile: упаковка графических библиотек для приложений glibc
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: Linux x86_64
# Подсистема: сборка пакетов
# Первое изменение: 02.12.2026, последнее изменение: 02.12.2026
# Статус доступа: общедоступный
.DEFAULT_GOAL := all
.PHONY: all check
all:
	+$(MAKE) -C ../.. glibc-graphics
check:
	bash check.sh ../../pkgs/.work/glibc-graphics/payload
	bash test.sh ../../pkgs/.work/glibc-graphics/payload
