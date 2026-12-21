// management-api.h: Короткие вызовы управления устройствами и модулями
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: SynAPI через нативные номера системных вызовов
// Подсистема: SDK, первое и последнее изменение: 03.12.2026
// Доступ: общедоступный
#ifndef SYNAPSE_MANAGEMENT_API_H
#define SYNAPSE_MANAGEMENT_API_H
#include <synapse/management.h>
#include <unistd.h>
// Получить снимок устройств или число записей при нулевой вместимости
static inline long syn_devices_snapshot(struct syn_device_info_v1 *items, size_t capacity) {
    return syscall(SYS_SYN_DEVICE_SNAPSHOT, items, capacity, sizeof(*items));
}
// Получить метаданные модулей без адресов памяти ядра
static inline long syn_modules_snapshot(struct syn_module_info_v1 *items, size_t capacity) {
    return syscall(SYS_SYN_MODULE_SNAPSHOT, items, capacity, sizeof(*items));
}
// Проверить и загрузить ELF-образ с ограничением прав в ядре
static inline long syn_module_load_image(const void *image, size_t bytes) {
    return syscall(SYS_SYN_MODULE_LOAD, image, bytes);
}
// Выгрузить модуль только при выполнении контракта остановки
static inline long syn_module_state_by_name(const char *name) {
    return syscall(SYS_SYN_MODULE_STATE, name);
}

static inline long syn_module_unload_name(const char *name) {
    return syscall(SYS_SYN_MODULE_UNLOAD, name);
}
// Перечислить доступные роли без передачи адресов таблиц методов в пользовательское пространство
static inline long syn_module_services_snapshot(struct syn_module_service_info_v1 *items, size_t capacity) {
    return syscall(SYS_SYN_MODULE_SERVICE_SNAPSHOT, items, capacity, sizeof(*items));
}
// Получить подтверждённые драйверами привязки
static inline long syn_device_bindings(struct syn_device_binding_v1 *items, size_t capacity) {
    return syscall(SYS_SYN_DEVICE_BINDINGS, items, capacity, sizeof(*items));
}
// Приостановить либо возобновить только обработку HID-ввода
static inline long syn_device_input_enable(const char *device_id, int enabled) {
    return syscall(SYS_SYN_DEVICE_INPUT_CONTROL, device_id, enabled);
}
// Передать путь, ядро читает файл и сохраняет источник прочитанных байтов
static inline long syn_module_load_file(const char *path) {
    return syscall(SYS_SYN_MODULE_LOAD_FILE, path);
}
// Получить происхождение и контрольную сумму каждого загруженного образа
static inline long syn_module_sources(struct syn_module_source_v1 *items, size_t capacity) {
    return syscall(SYS_SYN_MODULE_SOURCES, items, capacity, sizeof(*items));
}
#endif
