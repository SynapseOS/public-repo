#!/bin/bash
# bench.sh: Трассировка запуска программ через DTrace
# Автор: Елчинян Арен Артурович, 2026
# Архитектура: x86_64, ABI: SynapseOS Bash
# Подсистема: диагностика производительности
# Первое изменение: 10.12.2026
# Последнее изменение: 10.12.2026
# Доступ: общедоступный

set +e

DTRACE=${DTRACE:-/bin/dtrace}
LOG_ROOT=${LOG_ROOT:-/root}
STAMP=$(date +%Y%m%d-%H%M%S)
LOG_DIR="$LOG_ROOT/dtrace-bench-$STAMP"
mkdir -p "$LOG_DIR" 2>/dev/null

if [ ! -d "$LOG_DIR" ]; then
    LOG_DIR="/tmp/dtrace-bench-$STAMP"
    mkdir -p "$LOG_DIR" 2>/dev/null
fi

printf 'Журналы: %s\n' "$LOG_DIR"
uname -a >"$LOG_DIR/system.log" 2>&1
date >>"$LOG_DIR/system.log" 2>&1
cat /proc/mounts >>"$LOG_DIR/system.log" 2>&1

D_PROGRAM='
BEGIN {
    trace("DTRACE_BENCH_BEGIN");
}

syscall:::entry {
    self->syscall_start[probefunc] = timestamp;
    @calls[execname, probefunc] = count();
}

syscall:::return /self->syscall_start[probefunc] != 0/ {
    @nanoseconds[execname, probefunc] = sum(timestamp - self->syscall_start[probefunc]);
    self->syscall_start[probefunc] = 0;
}

fbt:kernel:ext4_find_path:entry {
    self->ext4_start = timestamp;
    @ext4_calls[execname] = count();
}

fbt:kernel:ext4_find_path:return /self->ext4_start != 0/ {
    @ext4_nanoseconds[execname] = sum(timestamp - self->ext4_start);
    self->ext4_start = 0;
}

END {
    printa(@calls);
    printa(@nanoseconds);
    printa(@ext4_calls);
    printa(@ext4_nanoseconds);
}
'

run_case() {
    name=$1
    seconds=$2
    shift 2

    printf '\n[%s] %s, таймаут %s с\n' "$name" "$*" "$seconds"
    printf '%s\n' "$*" >"$LOG_DIR/$name.command"
    date +%s >"$LOG_DIR/$name.start"

    "$DTRACE" -n "$D_PROGRAM" >"$LOG_DIR/$name.dtrace.log" 2>&1 &
    dtrace_pid=$!
    sleep 1

    "$@" >"$LOG_DIR/$name.log" 2>&1 &
    app_pid=$!

    (
        sleep "$seconds"
        kill -TERM "$app_pid" 2>/dev/null
        sleep 1
        kill -KILL "$app_pid" 2>/dev/null
    ) &
    watchdog_pid=$!

    wait "$app_pid" 2>/dev/null
    app_status=$?

    kill -TERM "$watchdog_pid" 2>/dev/null
    wait "$watchdog_pid" 2>/dev/null

    date +%s >"$LOG_DIR/$name.finish"
    printf 'status=%s\n' "$app_status" >>"$LOG_DIR/$name.finish"

    kill -INT "$dtrace_pid" 2>/dev/null
    sleep 1
    kill -TERM "$dtrace_pid" 2>/dev/null
    wait "$dtrace_pid" 2>/dev/null

    printf '[%s] завершено со статусом %s, следующий случай\n' "$name" "$app_status"
}

run_case bash 10 /bin/bash --noprofile --norc -c 'exit 0'
run_case weston-terminal 10 /bin/weston-terminal --help
run_case synapse-desktop 15 /bin/synapse-desktop --help
run_case i915-check 45 /bin/i915-check
run_case rimworld 120 /bin/bash --noprofile --norc -c 'cd /opt/rimworld && exec ./RimWorld'

printf '\nВсе случаи обработаны, журналы: %s\n' "$LOG_DIR"
