/*
    management.h: Нативные снимки устройств и модулей SynapseOS
    Автор: Елчинян Арен Артурович 2026
    Архитектура: x86_64, ABI: SynAPI, структуры версии 1
    Описание: В пользовательские записи не попадают адреса объектов ядра
    Подсистема: управление оборудованием
    Первое изменение: 03.12.2026
    Последнее изменение: 21.12.2026
    Доступ: общедоступный
*/
#ifndef SYNAPSE_MANAGEMENT_H
#define SYNAPSE_MANAGEMENT_H
#include <stddef.h>
#include <stdint.h>
#define SYS_SYN_DEVICE_SNAPSHOT 105010UL
#define SYS_SYN_MODULE_SNAPSHOT 105011UL
#define SYS_SYN_MODULE_LOAD 105012UL
#define SYS_SYN_MODULE_UNLOAD 105013UL
#define SYS_SYN_MODULE_SERVICE_SNAPSHOT 105014UL
#define SYS_SYN_DEVICE_BINDINGS 105015UL
#define SYS_SYN_DEVICE_INPUT_CONTROL 105016UL
#define SYS_SYN_MODULE_LOAD_FILE 105017UL
#define SYS_SYN_MODULE_SOURCES 105018UL
#define SYS_SYN_SYSTEM_SNAPSHOT 105019UL
#define SYS_SYN_NETDEV_SNAPSHOT 105020UL
#define SYS_SYN_NETDEV_IPV4_SNAPSHOT 105021UL
#define SYS_SYN_MODULE_STATE 105022UL
#define SYS_SYN_WIFI_CONTROL 105023UL
// Один снимок имён и счётчиков. Нулевая вместимость запрашивает число записей.
#define SYS_SYN_NETDEV_LIST 105024UL
#define SYN_NETDEV_LIST_MAX 12u
#define SYN_NET_WIFI (1U << 8)
#define SYN_NET_WIFI_USB (1U << 9)

// Снимок без удержания модуля. Использование службы требует отдельной ссылки.
enum syn_module_state_v1 {
    SYN_MODULE_UNLOADED = 0,
    SYN_MODULE_LOADING,
    SYN_MODULE_LOADED,
    SYN_MODULE_RUNNING,
    SYN_MODULE_FAILED,
    SYN_MODULE_UNLOADING
};

// PROC_SPAWN принимает последовательность строк с завершающими нулями.
// Первая строка задаёт абсолютный путь и argv[0].
#define SYN_SPAWN_MAX_ARGS 32U
#define SYN_SPAWN_MAX_BYTES 4096U

// Адреса представлены в порядке байтов хоста.
struct syn_netdev_ipv4_info_v1 {
    uint32_t address;
    uint32_t netmask;
    uint32_t gateway;
};

struct syn_file_info_v1 {
    uint64_t inode;
    int64_t size;
    uint32_t mode;
    uint32_t links;
};

struct syn_netdev_info_v1 {
    char name[16];
    uint32_t index;
    uint32_t mtu;
    uint32_t link_up;
    uint32_t flags;
    uint64_t rx_packets;
    uint64_t tx_packets;
    uint64_t rx_bytes;
    uint64_t tx_bytes;
};

// Только локальные показатели, без идентификаторов и сетевых адресов.
struct syn_system_snapshot_v1 {
    uint64_t uptime_seconds;
    uint64_t total_bytes;
    uint64_t free_bytes;
    uint64_t process_count;
};

#define SYN_MODULE_SOURCE_BOOT 1U
#define SYN_MODULE_SOURCE_FILE 2U
#define SYN_MODULE_SOURCE_MEMORY 3U
#define SYN_MODULE_SOURCE_PATH_MAX 512U

#define SYN_BINDING_BUILTIN 1U
#define SYN_BINDING_INPUT_CONTROL 2U
#define SYN_BINDING_INPUT_PAUSED 4U
#define SYN_BINDING_RESOURCE_CLAIM 8U
#define SYN_BINDING_CONNECTED 1U
#define SYN_BINDING_DISCONNECTED 2U
#define SYN_MANAGEMENT_VERSION 1U
#define SYN_DEVICE_PCI 1U
#define SYN_DEVICE_USB 2U
#define SYN_DEVICE_DETECTED 1U
#define SYN_DEVICE_CONNECTED 2U
#define SYN_DEVICE_DISCONNECTED 3U
#define SYN_DEVICE_FAILED 4U
struct syn_device_resource_v1 {
    uint64_t base;
    uint64_t length;
    uint32_t kind;
    uint32_t index;
};
struct syn_device_info_v1 {
    uint32_t version;
    uint32_t size;
    uint32_t bus;
    uint32_t state;
    uint16_t vendor;
    uint16_t product;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t protocol;
    uint8_t revision;
    char id[96];
    char parent[96];
    char location[96];
    uint32_t resource_count;
    uint32_t reserved;
    struct syn_device_resource_v1 resources[6];
};
struct syn_module_info_v1 {
    uint32_t version;
    uint32_t size;
    uint32_t state;
    uint32_t flags;
    uint32_t references;
    uint32_t abi;
    uint64_t image_bytes;
    char name[64];
    char module_version[32];
    char license[32];
    char arch[16];
};
// Состояние и источник копируются вместе, без гонки между двумя снимками
struct syn_module_source_v1 {
    uint32_t version, size;
    uint32_t kind, reserved;
    uint64_t file_bytes;
    char path[SYN_MODULE_SOURCE_PATH_MAX];
    uint8_t sha256[32];
    struct syn_module_info_v1 module;
};
struct syn_module_service_info_v1 {
    uint32_t version;
    uint32_t size;
    uint32_t interface_abi;
    uint32_t reserved;
    uint64_t table_bytes;
    char tag[64];
    char provider[64];
};
struct syn_device_binding_v1 {
    uint32_t version;
    uint32_t size;
    uint32_t flags;
    uint32_t state;
    char device_id[96];
    char driver[64];
    char module[64];
};
#if defined(__cplusplus)
static_assert(sizeof(syn_module_source_v1) == 744, "module source ABI size");
static_assert(sizeof(syn_device_binding_v1) == 240, "binding ABI size");
static_assert(sizeof(syn_device_info_v1) == 464, "device ABI size");
static_assert(sizeof(syn_module_info_v1) == 176, "module ABI size");
static_assert(sizeof(syn_module_service_info_v1) == 152, "service ABI size");
#else
_Static_assert(sizeof(struct syn_module_source_v1) == 744, "module source ABI size");
_Static_assert(sizeof(struct syn_device_binding_v1) == 240, "binding ABI size");
_Static_assert(sizeof(struct syn_device_info_v1) == 464, "device ABI size");
_Static_assert(sizeof(struct syn_module_info_v1) == 176, "module ABI size");
_Static_assert(sizeof(struct syn_module_service_info_v1) == 152, "service ABI size");
#endif
#endif
