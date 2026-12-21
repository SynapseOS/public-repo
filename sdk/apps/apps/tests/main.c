/*
    main.c: Проверка нативных вызовов, файлов и ожидания потоков
    Автор: Елчинян Арен Артурович, 2026
    Архитектура: x86_64, ABI: SynAPI
    Подсистема: тесты приложений
    Первое изменение: исходная дата не установлена
    Последнее изменение: 21.12.2026
    Доступ: общедоступный
*/
#ifdef SYN_NATIVE_CONSOLE
#include <synlibc.h>
#include <lumine/pointer.h>

static uint32_t word;
static uint32_t ready;

static void waiter(void *arg) {
    (void)arg;
    __atomic_store_n(&ready, 1, __ATOMIC_RELEASE);
    int rc = syn_futex_wait(&word, 0, 0);
    __atomic_store_n(&ready, rc == 0 ? 2 : 3, __ATOMIC_RELEASE);
    syn_thread_exit();
}

int main(int argc, char **argv) {
    if (argc > 1) {
        if (argc != 5 || strcmp(argv[0], "/bin/synapi-test") || strcmp(argv[1], "alpha beta") ||
            *argv[2] || strcmp(argv[3], "gamma delta") || strcmp(argv[4], "end") || argv[5]) {
            return 10;
        }
        syn_write_text("SynAPI argv OK\n");
    }
    const char bad[] = "/bin/synsh";
    // Первый аргумент занимает два байта. Ещё один нуль превышает лимит строк.
    char overflow[SYN_SPAWN_MAX_ARGS + 2] = {'/'};
    struct syn_netdev_ipv4_info_v1 ip;
    if ((int64_t)syscall2(SYS_SYN_PROC_SPAWN, (uintptr_t)bad, sizeof(bad) - 1) >= 0 ||
        (int64_t)syscall2(SYS_SYN_PROC_SPAWN, (uintptr_t)bad, SYN_SPAWN_MAX_BYTES + 1) >= 0 ||
        (int64_t)syscall2(SYS_SYN_PROC_SPAWN, (uintptr_t)overflow, sizeof(overflow)) >= 0 ||
        (int64_t)syscall2(SYS_SYN_PROC_SPAWN, (uintptr_t)"relative", sizeof("relative")) >= 0 ||
        syn_netdev_ipv4_snapshot(-1, &ip) >= 0 ||
        (int64_t)syscall3(SYS_SYN_NETDEV_IPV4_SNAPSHOT, 0, (uintptr_t)&ip, sizeof(ip) - 1) >= 0) {
        return 11;
    }
    syn_write_text("SynAPI argument checks OK\n");
    struct syn_file_info_v1 info;
    struct syn_netdev_info_v1 net;
    char name[256];
    if (syn_proc_get_name(name, sizeof(name)) || !*name ||
        syn_proc_get_name(name, 0) >= 0 || syn_clock_realtime() <= 0 ||
        syn_vfs_dup(-1) >= 0 || syn_vfs_stat(-1, &info) >= 0 ||
        syn_netdev_snapshot(-1, &net) >= 0) {
        return 1;
    }
    int fd = syn_vfs_open("/bin/synsh", O_RDONLY, 0);
    if (fd < 0) {
        return 2;
    }
    int dup = syn_vfs_dup(fd);
    syn_vfs_close(fd);
    if (dup < 0 || dup == fd || syn_vfs_stat(dup, &info) || info.size <= 0) {
        return 3;
    }
    syn_vfs_close(dup);
    const char files[] = "SynAPI files OK\n";
    syn_vfs_write(1, files, sizeof(files) - 1);
    if (syn_futex_wait(&word, 1, 0) >= 0 || syn_futex_wake(&word, 1, 0) != 0 ||
        syn_thread_create((uintptr_t)waiter, NULL) < 0) {
        return 4;
    }
    uint64_t deadline = syn_clock_monotonic() + 3000000;
    int woken = 0;
    while (syn_clock_monotonic() < deadline) {
        uint32_t state = __atomic_load_n(&ready, __ATOMIC_ACQUIRE);
        if (state >= 2) {
            break;
        }
        if (state == 1 && !woken) {
            woken = syn_futex_wake(&word, 1, 0);
        }
        syn_sleep(1);
    }
    if (woken != 1 || __atomic_load_n(&ready, __ATOMIC_ACQUIRE) != 2) {
        return 5;
    }
    const char ok[] = "SynAPI futex OK\n";
    syn_vfs_write(1, ok, sizeof(ok) - 1);

    // QMP задаёт 1/4 и 3/4 диапазона. PS/2 не выдаёт абсолютных координат.
    static struct syn_device_binding_v1 bindings[128];
    long count = syscall3(SYS_SYN_DEVICE_BINDINGS, (uintptr_t)bindings, 128, sizeof(*bindings));
    int bound = 0;
    for (long i = 0; i < count && i < 128; i++) {
        if (bindings[i].state == SYN_BINDING_CONNECTED && bindings[i].device_id[0] &&
            !(bindings[i].flags & SYN_BINDING_BUILTIN) &&
            !strcmp(bindings[i].driver, "virtio-input") &&
            !strcmp(bindings[i].module, "virtio-input")) {
            syn_write_text("SynAPI bound ");
            syn_write_text(bindings[i].device_id);
            syn_write_text("\n");
            bound = 1;
            break;
        }
    }
    if (!bound) {
        return 9;
    }
    struct syn_netdev_info_v1 devices[SYN_NETDEV_LIST_MAX];
    int networks = syn_netdev_list(NULL, 0);
    if (networks < 1 || syn_netdev_list(devices, SYN_NETDEV_LIST_MAX) != networks ||
        syn_netdev_list(NULL, 1) >= 0 ||
        (networks > 1 && syn_netdev_list(devices, 1) >= 0) ||
        (int64_t)syscall3(SYS_SYN_NETDEV_LIST, (uintptr_t)devices, SYN_NETDEV_LIST_MAX, 1) >= 0) {
        return 1;
    }
    syn_write_text("SynAPI network snapshot OK\n");
    if (syn_module_active("virtio-input") != 1 || syn_module_state("no-such-module") != SYN_MODULE_UNLOADED ||
        syn_module_active("") >= 0 || syn_module_active("posix") != syn_feature_available(SYN_FEATURE_POSIX)) {
        return 12;
    }
    syn_write_text("SynAPI module state OK\n");
    if (syn_module_unload("virtio-input") == 0) {
        return 8;
    }
    const char busy[] = "SynAPI unload refused\n";
    syn_vfs_write(1, busy, sizeof(busy) - 1);
    fd = syn_vfs_open("/dev/pointers", O_RDONLY | O_NONBLOCK, 0);
    if (fd < 0) {
        return 6;
    }
    deadline = syn_clock_monotonic() + 2000000;
    while (syn_clock_monotonic() < deadline) {
        struct syn_pointer_event event;
        if (syn_vfs_read(fd, &event, sizeof(event)) == sizeof(event) &&
            event.version == SYN_POINTER_VERSION && event.device > 1 &&
            event.flags == SYN_POINTER_ABSOLUTE && event.x >= 16380 && event.x <= 16388 &&
            event.y >= 49148 && event.y <= 49156) {
            const char tablet[] = "SynAPI tablet OK\n";
            syn_vfs_write(1, tablet, sizeof(tablet) - 1);
            syn_vfs_close(fd);
            return 0;
        }
        syn_sleep(1);
    }
    syn_vfs_close(fd);
    return 7;
}
#else
// apps/tests/main.c
// Test application for SynapseOS, test basic syscalls and threading
/*
    int main(void *arg) - entry point of the program, calls test().
*/

#include <synlibc.h>

void test(void *arg) {
    (void)arg;
    syn_sleep(1000);
    syn_printf("[sus] test thread exiting\n");
    syn_proc_exit(0);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    struct utsname uname_test;
    uname(&uname_test);

    syn_printf("[sus] sysname: %s, node: %s, %s\n", uname_test.sysname, uname_test.nodename, uname_test.domainname);
    syn_printf("[sus] release: %s, version: %s\n", uname_test.release, uname_test.version);
    syn_printf("[sus] machine: %s\n", uname_test.machine);

    syn_thread_create((uintptr_t)test, NULL);

    return 0;
}
#endif
