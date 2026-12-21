// ip.c: Адреса интерфейсов и подключённые маршруты
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: SynAPI или Linux (ELF64)
//
// Подключённые сети и шлюзы из SynAPI или procfs
// Подсистема: пользовательские сетевые утилиты
// Первое изменение в истории Git: 11.10.2026
// Последнее изменение: 21.12.2026
// Доступ: общедоступный

#ifdef SYN_NATIVE_CONSOLE
#include <synlibc.h>
#include <dev/net.h>

static int parse_ipv4(const char *text, uint32_t *value) {
    uint32_t v = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (*text < '0' || *text > '9') {
            return -1;
        }
        unsigned octet = 0;
        const char *start = text;
        while (*text >= '0' && *text <= '9') {
            octet = 10 * octet + (*text++ - '0');
            if (octet > 255 || (text - start > 1 && *start == '0')) {
                return -1;
            }
        }
        if (*text != (i == 3 ? 0 : '.')) {
            return -1;
        }
        ++text;
        v = (v << 8) | octet;
    }
    *value = v;
    return 0;
}

static void ipv4(uint32_t address) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        if (shift != 24) {
            syn_write_text(".");
        }
        syn_write_u64((address >> shift) & 255);
    }
}

static int prefix(uint32_t mask) {
    uint32_t inverse = ~mask;
    if (!mask || (inverse & (inverse + 1))) {
        return -1;
    }
    int bits = 0;
    for (; mask; mask <<= 1) {
        ++bits;
    }
    return bits;
}

static void link_info(const struct syn_netdev_info_v1 *dev) {
    syn_write_u64(dev->index);
    syn_write_text(": ");
    syn_write_text(dev->name);
    syn_write_text(" mtu ");
    syn_write_u64(dev->mtu);
    syn_write_text(dev->link_up ? " state UP\n" : " state DOWN\n");
    uint8_t mac[6];
    if (syn_netdev_mac_get(dev->index, mac, sizeof(mac)) == 6) {
        const char hex[] = "0123456789abcdef";
        char text[18];
        for (int i = 0; i < 6; ++i) {
            text[i * 3] = hex[mac[i] >> 4];
            text[i * 3 + 1] = hex[mac[i] & 15];
            text[i * 3 + 2] = i == 5 ? 0 : ':';
        }
        syn_write_text("    link/ether ");
        syn_write_text(text);
        syn_write_text("\n");
    }
}

static void show(const struct syn_netdev_info_v1 *dev, int route, int link) {
    if (!route) {
        link_info(dev);
    }
    if (link || (route && !dev->link_up)) {
        return;
    }
    struct syn_netdev_ipv4_info_v1 ip;
    if (!syn_netdev_ipv4_snapshot(dev->index, &ip) && ip.address) {
        int bits = prefix(ip.netmask);
        if (route && bits < 0) {
            return;
        }
        if (route && ip.gateway) {
            syn_write_text("default via ");
            ipv4(ip.gateway);
            syn_write_text(" dev ");
            syn_write_text(dev->name);
            syn_write_text("\n");
        }
        if (!route) {
            syn_write_text("    inet ");
        }
        ipv4(route ? ip.address & ip.netmask : ip.address);
        if (bits >= 0) {
            syn_write_text("/");
            syn_write_u64(bits);
        }
        if (route) {
            syn_write_text(" dev ");
            syn_write_text(dev->name);
            syn_write_text(" src ");
            ipv4(ip.address);
        }
        syn_write_text("\n");
    }
    char v6[40] = {0};
    if (!route && syn_netdev_get_ipv6(dev->index, v6, sizeof(v6)) > 0 && strcmp(v6, "::")) {
        syn_write_text("    inet6 ");
        syn_write_text(v6);
        syn_write_text("\n");
    }
}

int main(int argc, char **argv) {
    const char *cmd = argc > 1 ? argv[1] : "addr";
    int set = !strcmp(cmd, "set");
    int route = !strcmp(cmd, "route") || !strcmp(cmd, "r");
    int link = !strcmp(cmd, "link") || !strcmp(cmd, "l");
    const char *name = NULL;
    if (set && argc == 6) {
        name = argv[2];
    } else if (!set && (link || route || !strcmp(cmd, "addr") || !strcmp(cmd, "a"))) {
        int i = 2;
        if (i < argc && !strcmp(argv[i], "show")) {
            ++i;
        }
        if (i < argc && !strcmp(argv[i], "dev")) {
            if (++i == argc) {
                goto usage;
            }
        }
        if (i < argc) {
            name = argv[i++];
        }
        if (i < argc) {
            goto usage;
        }
    } else {
        goto usage;
    }
    struct syn_netdev_info_v1 dev;
    for (int pos = 0; !syn_netdev_snapshot(pos, &dev); ++pos) {
        if (name && strcmp(dev.name, name)) {
            continue;
        }
        if (set) {
            struct syn_netdev_ipv4_info_v1 ip;
            if (parse_ipv4(argv[3], &ip.address) || parse_ipv4(argv[4], &ip.netmask) ||
                parse_ipv4(argv[5], &ip.gateway) || !ip.address || prefix(ip.netmask) < 0) {
                syn_write_text("ip: invalid IPv4 configuration\n");
                return 1;
            }
            if (syn_netdev_set_ipv4(dev.index, &ip)) {
                syn_write_text("ip: configuration failed\n");
                return 1;
            }
            syn_write_text("IPv4 configuration queued.\n");
            return 0;
        }
        show(&dev, route, link);
        if (name) {
            return 0;
        }
    }
    if (name) {
        syn_write_text("ip: interface not found\n");
        return 1;
    }
    return 0;
usage:
    syn_write_text("ip [link|addr|route] [show] [dev NAME]\nip set NAME ADDRESS NETMASK GATEWAY\n");
    return 1;
}
#else
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <arpa/inet.h>
// Номера SynAPI для запросов о сетевых интерфейсах
#define NET_COUNT 106000
#define NET_NAME 106001
#define NET_IPV4 106002
#define NET_IPV6 106003
#define NET_LINK 106004
#define NET_MAC 106009
static int print_routes(void) {
    FILE *f = fopen("/proc/net-interfaces", "r");
    if (!f) {
        perror("ip: route metadata");
        return 1;
    }
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        int index, up;
        char ip[16], mask[16], gateway[16], extra, name[64] = {0};
        struct in_addr a, m, g;
        if (sscanf(line, "%d %15s %15s %15s %d %c", &index, ip, mask, gateway, &up,
                   &extra) != 5 ||
            index < 0 || up != 1 || inet_pton(AF_INET, ip, &a) != 1 || !a.s_addr ||
            inet_pton(AF_INET, mask, &m) != 1 || inet_pton(AF_INET, gateway, &g) != 1) {
            continue;
        }
        uint32_t bits = ntohl(m.s_addr), inverse = ~bits;
        if (!bits || (inverse & (inverse + 1))) {
            continue;
        }
        unsigned prefix = 0;
        for (uint32_t v = bits; v; v <<= 1) {
            prefix++;
        }
        if (syscall(NET_NAME, index, name, sizeof(name)) < 0) {
            continue;
        }
        struct in_addr network = {a.s_addr & m.s_addr};
        char text[16];
        if (!inet_ntop(AF_INET, &network, text, sizeof(text))) {
            continue;
        }
        printf("%s/%u dev %s src %s\n", text, prefix, name, ip);
        if (g.s_addr) {
            printf("gateway %s dev %s\n", gateway, name);
        }
    }
    fclose(f);
    return 0;
}
int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "route")) {
        return print_routes();
    }
    if (argc == 6 && !strcmp(argv[1], "set")) {
        int index = -1;
        long count = syscall(NET_COUNT);
        for (int i = 0; i < count; i++) {
            char name[64] = {0};
            syscall(NET_NAME, i, name, sizeof(name));
            if (!strcmp(name, argv[2])) {
                index = i;
            }
        }
        struct in_addr address[3];
        if (index < 0 || inet_pton(AF_INET, argv[3], &address[0]) != 1 ||
            inet_pton(AF_INET, argv[4], &address[1]) != 1 ||
            inet_pton(AF_INET, argv[5], &address[2]) != 1) {
            fprintf(stderr, "ip: invalid interface, IPv4, netmask or gateway\n");
            return 1;
        }
        if (syscall(106024, index, address) < 0) {
            perror("ip: configuration");
            return 1;
        }
        puts("IPv4 configuration queued.");
        return 0;
    }
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "addr") && strcmp(argv[1], "a"))) {
        fprintf(
            stderr,
            "usage: ip [addr|a|route]\n       ip set INTERFACE IP NETMASK GATEWAY\n");
        return 1;
    }
    long count = syscall(NET_COUNT);
    if (count < 0) {
        perror("ip: network discovery");
        return 1;
    }
    if (!count) {
        puts("No network interfaces.");
    }
    for (int i = 0; i < count; i++) {
        char name[64] = {0}, ipv4[16] = {0}, ipv6[64] = {0};
        uint8_t mac[6] = {0};
        if (syscall(NET_NAME, i, name, sizeof(name)) < 0 ||
            syscall(NET_IPV4, i, ipv4, sizeof(ipv4)) < 0) {
            perror("ip: interface");
            return 1;
        }
        syscall(NET_IPV6, i, ipv6, sizeof(ipv6));
        syscall(NET_MAC, i, mac, sizeof(mac));
        printf("%s: %s\n  inet %s%s\n  link/ether %02x:%02x:%02x:%02x:%02x:%02x\n",
               name, syscall(NET_LINK, i) == 2 ? "UP" : "DOWN", ipv4,
               !strcmp(ipv4, "0.0.0.0") ? " (no IPv4 address yet)" : "", mac[0], mac[1],
               mac[2], mac[3], mac[4], mac[5]);
        if (ipv6[0] && strcmp(ipv6, "::")) {
            printf("  inet6 %s\n", ipv6);
        }
    }
    return 0;
}

#endif
