// module.h: Метаданные файлов модулей ядра
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64 и AArch64, ABI: ELF64 SynapseOS
// Подсистема: SDK модулей, первое и последнее изменение: 03.12.2026
// Доступ: общедоступный
#ifndef SYNAPSE_MODULE_FILE_H
#define SYNAPSE_MODULE_FILE_H
#include <stdint.h>
#define SYN_MODULE_DIRECTORY "/synapse/modules/"
#define SYN_MODULE_SUFFIX ".skm"
#define SYN_MODULE_FILE_ABI 8U
#define SYN_MODULE_FILE_MAGIC UINT64_C(0x53594e4d4f4431)
struct syn_module_file_info_v1 {
    uint64_t magic;
    uint32_t abi, flags;
    char name[64], version[32], license[32];
    uint64_t init, fini;
    char arch[16];
};
#if defined(__cplusplus)
static_assert(sizeof(syn_module_file_info_v1) == 176, "module file metadata size");
#else
_Static_assert(sizeof(struct syn_module_file_info_v1) == 176, "module file metadata size");
#endif
#endif
