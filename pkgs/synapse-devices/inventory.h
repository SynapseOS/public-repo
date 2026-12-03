// inventory.h: Чтение снимка устройств ядра
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: Qt6 и POSIX
// Подсистема: диспетчер устройств
// Первое изменение: 03.12.2026, последнее изменение: 03.12.2026
// Доступ: общедоступный
#pragma once
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QStringList>
#include <QVector>
#include <synapse/management-api.h>
#include <cerrno>
#include <cstring>

struct DeviceRecord {
    QString id, parent, bus, category, name, state;
    bool inputControl = false;
    bool inputPaused = false;
    QMap<QString, QString> properties;
};

// Получить понятное имя класса PCI без предположения о работающем драйвере
inline QString pciCategory(unsigned value) {
    switch (value) {
    case 1: return QStringLiteral("Накопители и контроллеры");
    case 2: return QStringLiteral("Сетевые адаптеры");
    case 3: return QStringLiteral("Видеоадаптеры");
    case 4: return QStringLiteral("Аудио и мультимедиа");
    case 6: return QStringLiteral("Мосты и системные устройства");
    case 12: return QStringLiteral("Контроллеры шин");
    default: return QStringLiteral("Прочие устройства PCI");
    }
}

// Использовать штатную базу имён PCI, числовые идентификаторы остаются в свойствах
inline QString pciDeviceName(uint16_t vendor, uint16_t product) {
    static const QMap<quint32, QString> names = []() {
        QMap<quint32, QString> map;
        QFile file(QStringLiteral("/usr/share/hwdata/pci.ids"));
        if (!file.open(QIODevice::ReadOnly)) {
            return map;
        }
        quint32 current = 0;
        bool haveVendor = false;
        QString vendorName;
        size_t bytes = 0;
        while (!file.atEnd() && bytes < 8U * 1024U * 1024U) {
            const QByteArray line = file.readLine(4096);
            bytes += size_t(line.size());
            if (line.startsWith("C ")) {
                break;
            }
            if (line.size() < 6 || line[0] == '#' || line.startsWith("\t\t")) {
                continue;
            }
            bool ok = false;
            if (line[0] != '\t') {
                current = line.left(4).toUInt(&ok, 16);
                haveVendor = ok;
                vendorName = QString::fromUtf8(line.mid(4)).trimmed();
            } else if (haveVendor) {
                const quint32 device = line.mid(1, 4).toUInt(&ok, 16);
                if (ok) {
                    map[(current << 16U) | device] =
                        vendorName + " " + QString::fromUtf8(line.mid(5)).trimmed();
                }
            }
        }
        return map;
    }();
    return names.value((quint32(vendor) << 16U) | product);
}

// Разбирать только согласованную версию снимка, повреждённые записи не принимать
inline bool parseInventory(const QByteArray &bytes, QVector<DeviceRecord> &records, QString &error) {
    records.clear();
    const auto lines = bytes.split('\n');
    if (lines.isEmpty() || lines.first() != "SYNAPSE_DEVICES\t1" || !bytes.endsWith('\n')) {
        error = QStringLiteral("Ядро не предоставляет снимок устройств версии 1");
        return false;
    }
    QMap<QString, bool> ids;
    for (qsizetype i = 1; i < lines.size(); i++) {
        if (lines[i].isEmpty()) {
            continue;
        }
        const auto f = QString::fromUtf8(lines[i]).split('\t');
        if (f.size() != 12 || f[1].size() > 160 || ids.contains(f[1]) ||
            !QRegularExpression(QStringLiteral("^[A-Za-z0-9:._-]+$")).match(f[1]).hasMatch() ||
            (f[0] != "pci" && f[0] != "usb")) {
            records.clear();
            error = QStringLiteral("Повреждённая или повторная запись устройства, строка %1").arg(i + 1);
            return false;
        }
        const QRegularExpression hex4(QStringLiteral("^[0-9a-fA-F]{4}$"));
        const QRegularExpression hex2(QStringLiteral("^[0-9a-fA-F]{2}$"));
        bool valid = f[1].startsWith(f[0] + ":") && hex4.match(f[3]).hasMatch() &&
            hex4.match(f[4]).hasMatch() && hex2.match(f[5]).hasMatch() &&
            hex2.match(f[6]).hasMatch() && hex2.match(f[7]).hasMatch() && hex2.match(f[8]).hasMatch() &&
            QStringList{"detected", "connected", "disconnected", "failed", "unknown"}.contains(f[9]);
        for (const auto &field : f) {
            valid = valid && field.size() <= 4096 && !field.contains(QChar(0));
        }
        if (!valid) {
            records.clear();
            error = QStringLiteral("Неверные поля устройства, строка %1").arg(i + 1);
            return false;
        }
        ids.insert(f[1], true);
        bool ok = false;
        const unsigned code = f[5].toUInt(&ok, 16);
        if (!ok) {
            records.clear();
            error = QStringLiteral("Неверный код класса устройства");
            return false;
        }
        DeviceRecord d;
        d.id = f[1]; d.parent = f[2]; d.bus = f[0]; d.state = f[9];
        d.category = d.bus == "pci" ? pciCategory(code) : QStringLiteral("Устройства USB");
        d.name = QStringLiteral("%1 %2:%3").arg(d.category, f[3], f[4]);
        const QStringList keys = {"Шина", "Идентификатор", "Родитель", "Производитель (ID)",
            "Устройство (ID)", "Класс", "Подкласс", "Протокол", "Ревизия", "Состояние ядра",
            "Расположение", "Проверенные ресурсы"};
        for (qsizetype j = 0; j < keys.size(); j++) {
            d.properties.insert(keys[j], f[j]);
        }
        d.properties.insert(QStringLiteral("Привязанный драйвер"),
                            QStringLiteral("Привязка не опубликована ядром"));
        records.push_back(d);
    }
    error.clear();
    return true;
}

// Нативный снимок является основным источником, текстовый формат нужен только для диагностики и тестов
inline bool readNativeInventory(QVector<DeviceRecord> &records, QString &error) {
    QVector<syn_device_info_v1> items(4096);
    const long count = syn_devices_snapshot(items.data(), size_t(items.size()));
    if (count < 0) {
        error = QString::fromLocal8Bit(strerror(errno));
        return false;
    }
    if (count > items.size()) {
        error = QStringLiteral("Неверный размер снимка SynAPI");
        return false;
    }
    records.clear();
    for (long index = 0; index < count; index++) {
        const auto &item = items[index];
        if (item.version != SYN_MANAGEMENT_VERSION || item.size != sizeof(item) || item.resource_count > 6U ||
            !memchr(item.id, 0, sizeof(item.id)) || !memchr(item.parent, 0, sizeof(item.parent)) ||
            !memchr(item.location, 0, sizeof(item.location))) {
            error = QStringLiteral("Неподдерживаемая запись SynAPI");
            records.clear();
            return false;
        }
        DeviceRecord d;
        d.id = QString::fromUtf8(item.id);
        d.parent = QString::fromUtf8(item.parent);
        d.bus = item.bus == SYN_DEVICE_PCI ? "pci" : "usb";
        d.state = item.state == SYN_DEVICE_DETECTED ? "detected" :
            item.state == SYN_DEVICE_CONNECTED ? "connected" :
            item.state == SYN_DEVICE_DISCONNECTED ? "disconnected" : "failed";
        d.category = item.bus == SYN_DEVICE_PCI ? pciCategory(item.class_code) : QStringLiteral("Устройства USB");
        const QString vendor = QString::number(item.vendor, 16).rightJustified(4, '0');
        const QString product = QString::number(item.product, 16).rightJustified(4, '0');
        d.name = QStringLiteral("%1 %2:%3").arg(d.category, vendor, product);
        if (item.bus == SYN_DEVICE_PCI) {
            const QString known = pciDeviceName(item.vendor, item.product);
            if (!known.isEmpty()) {
                d.name = known;
            }
        }
        QStringList resources;
        for (uint32_t j = 0; j < item.resource_count; j++) {
            const auto &entry = item.resources[j];
            resources.append(QString("BAR%1 %2 0x%3, %4 байт").arg(entry.index)
                .arg(entry.kind == 1 ? "memory" : "io").arg(entry.base, 0, 16).arg(entry.length));
        }
        d.properties = {{"Шина", d.bus}, {"Идентификатор", d.id}, {"Родитель", d.parent},
            {"Производитель (ID)", vendor}, {"Устройство (ID)", product},
            {"Класс", QString::number(item.class_code, 16)}, {"Подкласс", QString::number(item.subclass, 16)},
            {"Протокол", QString::number(item.protocol, 16)}, {"Ревизия", QString::number(item.revision, 16)},
            {"Состояние ядра", d.state}, {"Расположение", QString::fromUtf8(item.location)},
            {"Проверенные ресурсы", resources.isEmpty() ? QStringLiteral("Не опубликованы") : resources.join("\n")},
            {"Привязанный драйвер", QStringLiteral("Привязка не опубликована ядром")}};
        records.push_back(d);
    }
    QVector<syn_device_binding_v1> bindings(4096);
    const long bindingCount = syn_device_bindings(bindings.data(), size_t(bindings.size()));
    if (bindingCount >= 0 && bindingCount <= bindings.size()) {
        for (auto &device : records) {
            QStringList drivers;
            QStringList owners;
            QStringList resourceOwners;
            for (long index = 0; index < bindingCount; index++) {
                const auto &entry = bindings[index];
                if (entry.version != 1 || entry.size != sizeof(entry) ||
                    !memchr(entry.device_id, 0, sizeof(entry.device_id)) ||
                    !memchr(entry.driver, 0, sizeof(entry.driver)) || !memchr(entry.module, 0, sizeof(entry.module)) ||
                    device.id != QString::fromUtf8(entry.device_id)) {
                    continue;
                }
                if (entry.flags & SYN_BINDING_RESOURCE_CLAIM) {
                    resourceOwners.append(QString::fromUtf8(entry.module));
                    continue;
                }
                drivers.append(QString::fromUtf8(entry.driver));
                owners.append(entry.flags & SYN_BINDING_BUILTIN ? QStringLiteral("Встроен в ядро") :
                    QString::fromUtf8(entry.module));
                if (entry.state == SYN_BINDING_CONNECTED && (entry.flags & SYN_BINDING_INPUT_CONTROL)) {
                    device.inputControl = true;
                    device.inputPaused = (entry.flags & SYN_BINDING_INPUT_PAUSED) != 0;
                }
            }
            if (!drivers.isEmpty()) {
                device.properties[QStringLiteral("Привязанный драйвер")] = drivers.join("\n");
                device.properties[QStringLiteral("Модуль драйвера")] = owners.join("\n");
            }
            if (!resourceOwners.isEmpty()) {
                device.properties[QStringLiteral("Владелец закреплённых ресурсов")] = resourceOwners.join("\n");
            }
            if (device.inputControl) {
                device.properties[QStringLiteral("Обработка ввода")] = device.inputPaused ?
                    QStringLiteral("Приостановлена") : QStringLiteral("Включена");
            }
        }
    }
    error.clear();
    return true;
}

// Ограничить размер читаемого снимка и не подменять отсутствие интерфейса пустым успехом
inline bool readInventory(const QString &path, QVector<DeviceRecord> &records, QString &error) {
    if (path == QStringLiteral("/proc/device-inventory")) {
        return readNativeInventory(records, error);
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return false;
    }
    const auto bytes = file.read(4 * 1024 * 1024 + 1);
    if (bytes.size() > 4 * 1024 * 1024) {
        error = QStringLiteral("Снимок превышает допустимый размер");
        return false;
    }
    return parseInventory(bytes, records, error);
}
