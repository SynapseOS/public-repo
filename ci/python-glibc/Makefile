# Отдельная проверка CPython вне списка пакетов образа
JOBS ?= 2
export JOBS
.PHONY: test check
test: check
	bash build.sh
check:
	bash -n build.sh
	bash -n recipe.sh
	bash -n guest.sh
	python3 -IB verify.py --check
