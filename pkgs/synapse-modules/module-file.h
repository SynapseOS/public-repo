// module-file.h: Проверка файла SKM перед действиями менеджера
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64 и AArch64, ABI: ELF64 и Qt6
// Подсистема: менеджер модулей, первое и последнее изменение: 03.12.2026
// Доступ: общедоступный
#pragma once
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QRegularExpression>
#include <synapse/module.h>
#include <elf.h>
#include <cstring>

// Сверить смещение до копирования структуры из недоверенного файла
inline bool moduleRange(const QByteArray &bytes, uint64_t offset, uint64_t size) {
    return offset <= uint64_t(bytes.size()) && size <= uint64_t(bytes.size()) - offset;
}

// Проверить имя, которое ядро использует для управления экземпляром
inline bool moduleName(const QString &name) {
    return QRegularExpression("^[A-Za-z0-9_-]{1,63}$").match(name).hasMatch();
}

// Копировать ELF без невыровненных разыменований и проверить все границы метаданных
inline bool moduleFile(const QString &path, syn_module_file_info_v1 &info, QByteArray &bytes,
                       QString &error, bool installed = true) {
    const QFileInfo fileInfo(path);
    if (!path.endsWith(SYN_MODULE_SUFFIX) || !fileInfo.isFile() || fileInfo.isSymLink() ||
        (installed && (!path.startsWith(SYN_MODULE_DIRECTORY) ||
         QDir::cleanPath(path) != path || fileInfo.canonicalFilePath() != path))) {
        error = "Нужен обычный файл .skm в /synapse/modules/";
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() < qint64(sizeof(Elf64_Ehdr)) ||
        file.size() > 8 * 1024 * 1024) {
        error = "Не удалось прочитать модуль размером до 8 МиБ";
        return false;
    }
    bytes = file.read(8 * 1024 * 1024 + 1);
    if (bytes.size() != file.size()) {
        error = "Файл модуля изменился во время чтения";
        return false;
    }
    Elf64_Ehdr header;
    memcpy(&header, bytes.constData(), sizeof(header));
#if defined(__aarch64__)
    constexpr unsigned machine = EM_AARCH64;
    const char *architecture = "arm64";
#else
    constexpr unsigned machine = EM_X86_64;
    const char *architecture = "amd64";
#endif
    if (memcmp(header.e_ident, ELFMAG, SELFMAG) || header.e_ident[EI_CLASS] != ELFCLASS64 ||
        header.e_ident[EI_DATA] != ELFDATA2LSB || header.e_ident[EI_VERSION] != EV_CURRENT ||
        header.e_version != EV_CURRENT || (header.e_type != ET_DYN && header.e_type != ET_EXEC) ||
        header.e_machine != machine ||
        header.e_ehsize != sizeof(header) || header.e_shentsize != sizeof(Elf64_Shdr) ||
        header.e_shnum == 0 || header.e_shstrndx >= header.e_shnum ||
        !moduleRange(bytes, header.e_shoff, uint64_t(header.e_shnum) * sizeof(Elf64_Shdr))) {
        error = "Несовместимый или повреждённый ELF модуля";
        return false;
    }
    Elf64_Shdr strings;
    memcpy(&strings, bytes.constData() + header.e_shoff + header.e_shstrndx * sizeof(strings), sizeof(strings));
    if (strings.sh_type != SHT_STRTAB || !moduleRange(bytes, strings.sh_offset, strings.sh_size)) {
        error = "Повреждена таблица имён ELF";
        return false;
    }
    bool found = false;
    for (unsigned index = 0; index < header.e_shnum; index++) {
        Elf64_Shdr section;
        memcpy(&section, bytes.constData() + header.e_shoff + index * sizeof(section), sizeof(section));
        if (section.sh_name >= strings.sh_size) {
            error = "Неверное имя секции ELF";
            return false;
        }
        const char *name = bytes.constData() + strings.sh_offset + section.sh_name;
        if (!memchr(name, 0, strings.sh_size - section.sh_name)) {
            error = "Незавершённое имя секции ELF";
            return false;
        }
        if (strcmp(name, ".syn_modinfo") != 0) {
            continue;
        }
        if (found || section.sh_size < sizeof(info) || !moduleRange(bytes, section.sh_offset, section.sh_size)) {
            error = "Повреждены метаданные модуля";
            return false;
        }
        memcpy(&info, bytes.constData() + section.sh_offset, sizeof(info));
        found = true;
    }
    if (!found || info.magic != SYN_MODULE_FILE_MAGIC || info.abi != SYN_MODULE_FILE_ABI ||
        !memchr(info.name, 0, sizeof(info.name)) || !memchr(info.version, 0, sizeof(info.version)) ||
        !memchr(info.license, 0, sizeof(info.license)) || !memchr(info.arch, 0, sizeof(info.arch)) ||
        strcmp(info.arch, architecture) != 0 || !moduleName(QString::fromUtf8(info.name))) {
        error = "Не найдены совместимые метаданные SKM ABI 8";
        return false;
    }
    error.clear();
    return true;
}
