/*
    net.h: Сетевые вызовы synlibc
    Автор изменений: Елчинян Арен Артурович, 2026
    Архитектура: AMD64, ABI: SynAPI
    Подсистема: сетевые интерфейсы и соединения
    Первое изменение: исходная дата не установлена
    Последнее изменение: 21.12.2026
    Доступ: общедоступный
*/
#ifndef SYNLIBC_NET
#define SYNLIBC_NET 1

#include <stdint.h>
#include <stddef.h>

int syn_netdev_get_count(void);
int syn_netdev_get_name(int dev_id, char *buf, size_t size);
int syn_netdev_get_ipv4(int dev_id, char *buf, size_t size);
int syn_netdev_get_ipv6(int dev_id, char *buf, size_t size);
int syn_netdev_mac_get(int dev_id, uint8_t *mac, size_t size);
int syn_netdev_get_link(int dev_id);
ssize_t syn_netdev_raw_send(int dev_id, const void *buf, size_t len);
int syn_tcp_connect(const char *ip, uint16_t port);
ssize_t syn_tcp_send(int conn_id, const void *buf, size_t len);
int syn_tcp_close(int conn_id);
ssize_t syn_tcp_recv(int conn_id, void *buf, size_t len, uint32_t timeout_ms);

#endif