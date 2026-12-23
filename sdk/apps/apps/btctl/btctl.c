/*
    btctl.c: Управление Bluetooth-адаптерами через /dev/bthciN
    Автор: Елчинян Арен Артурович, 2026
    Архитектура: x86_64, ABI: Linux-compatible userspace и HCI H4
    Описание: Сброс, сведения, сканирование LE и BR/EDR, включение приёма
    Подсистема: пользовательские программы, Bluetooth
    Первое изменение: 23.11.2026
    Последнее изменение: 22.12.2026
    Доступ: общедоступный
*/

#define _GNU_SOURCE
#include <lumine/bthci.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef BT_DEVICE
#define BT_DEVICE "/dev/bthci0"
#endif

// Служба отличает неподдерживаемое выключение сканирования от временного сбоя транспорта
#define BT_DOWN_UNSUPPORTED 3
#define BT_NOT_READY 4
#define HCI_RESET 0x0c03u
#define HCI_INQUIRY 0x0401u
#define HCI_INQUIRY_CANCEL 0x0402u
#define HCI_WRITE_NAME 0x0c13u
#define HCI_WRITE_SCAN_ENABLE 0x0c1au
#define HCI_WRITE_CLASS 0x0c24u
#define HCI_WRITE_INQUIRY_MODE 0x0c45u
#define HCI_WRITE_PAIRING 0x0c56u
#define HCI_WRITE_LE_HOST 0x0c6du
#define HCI_SET_EVENT_MASK 0x0c01u
#define HCI_READ_LOCAL_VERSION 0x1001u
#define HCI_READ_BUFFER_SIZE 0x1005u
#define HCI_READ_BD_ADDR 0x1009u
#define HCI_LE_SET_EVENT_MASK 0x2001u
#define HCI_LE_SET_SCAN_PARAMS 0x200bu
#define HCI_LE_SET_SCAN_ENABLE 0x200cu
#define HCI_LE_EXT_SCAN_PARAMS 0x2041u
#define HCI_LE_EXT_SCAN_ENABLE 0x2042u

struct event {
    uint8_t code, len, data[255];
    bool unsupported;
};

struct bt_device {
    uint8_t address[6];
    int8_t rssi;
    uint32_t cod;
    char name[64];
    unsigned seen;
};

static struct bt_device found[64];
static unsigned found_count;
static bool live;
static bool searching;
static const uint8_t event_mask[8] = {0xff, 0xff, 0xfb, 0xff, 0x07, 0xf8, 0xbf, 0x3d};
// Общая граница для всех команд одной инициализации в фоновой службе.
static int64_t adapter_deadline;

static int64_t milliseconds(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) {
        perror("clock_gettime");
        exit(1);
    }
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

// Кадр H4 может занимать несколько чтений, устройство открыто без блокировок
static int transfer(int fd, uint8_t *p, size_t n, int tx, int64_t until) {
    if (adapter_deadline && adapter_deadline < until) {
        until = adapter_deadline;
    }
    while (n) {
        int64_t left = until - milliseconds();
        if (left <= 0) {
            errno = ETIMEDOUT;
            return -1;
        }
        struct pollfd port = {fd, tx ? POLLOUT : POLLIN, 0};
        int ready = poll(&port, 1, (int)left);
        if (ready < 0 && errno == EINTR) {
            continue;
        }
        if (ready <= 0) {
            if (!ready) {
                errno = ETIMEDOUT;
            }
            return -1;
        }
        ssize_t out = tx ? write(fd, p, n) : read(fd, p, n);
        if (out < 0 && (errno == EAGAIN || errno == EINTR)) {
            continue;
        }
        if (out <= 0) {
            if (!out) {
                errno = EIO;
            }
            return -1;
        }
        p += out;
        n -= (size_t)out;
    }
    return 0;
}

// Пропустить остаток кадра неизвестного типа по его объявленной длине
static int frame_skip(int fd, uint8_t type, uint8_t a, uint8_t b, int64_t until) {
    unsigned rest;
    if (type == SYN_BTHCI_H4_ACL) {
        uint8_t dlen[2];
        if (transfer(fd, dlen, 2, 0, until)) {
            return -1;
        }
        (void)a;
        (void)b;
        rest = (unsigned)dlen[0] | ((unsigned)dlen[1] << 8);
    } else if (type == SYN_BTHCI_H4_SCO) {
        // Длина данных SCO идёт третьим байтом заголовка, читаем её отдельно
        (void)a;
        (void)b;
        uint8_t dlen;
        if (transfer(fd, &dlen, 1, 0, until)) {
            return -1;
        }
        rest = dlen;
    } else {
        errno = EPROTO;
        return -1;
    }
    uint8_t skip[64];
    while (rest) {
        unsigned chunk = rest > sizeof(skip) ? sizeof(skip) : rest;
        if (transfer(fd, skip, chunk, 0, until)) {
            return -1;
        }
        rest -= chunk;
    }
    return 0;
}

// Следующее событие H4 типа 04 с ограничением по времени
static int event_read(int fd, struct event *ev, int64_t until) {
    uint8_t header[3];
    for (;;) {
        if (transfer(fd, header, sizeof(header), 0, until)) {
            return -1;
        }
        if (header[0] == SYN_BTHCI_H4_EVENT) {
            break;
        }
        if (frame_skip(fd, header[0], header[1], header[2], until)) {
            return -1;
        }
    }
    ev->code = header[1];
    ev->len = header[2];
    return transfer(fd, ev->data, ev->len, 0, until);
}

// Оставить в журнале интерфейса только код команды и ответ контроллера
static void hci_error(unsigned op, uint8_t status) {
    fprintf(stderr, "%sHCI %04x status %02x\n", searching ? "btctl: discovery " : "", op, status);
}

// Дождаться завершения команды, пропуская асинхронные события контроллера
static int command(int fd, unsigned op, const uint8_t *arg, unsigned len, struct event *ev) {
    ev->unsupported = false;
    uint8_t packet[259] = {SYN_BTHCI_H4_COMMAND, (uint8_t)op, (uint8_t)(op >> 8), (uint8_t)len};
    int64_t until = milliseconds() + 3000;
    if (len) {
        memcpy(packet + 4, arg, len);
    }
    if (transfer(fd, packet, len + 4, 1, until)) {
        return -1;
    }
    while (!event_read(fd, ev, until)) {
        if (ev->code == 0x0e && ev->len >= 4 && ev->data[1] == packet[1] && ev->data[2] == packet[2]) {
            if (!ev->data[3]) {
                return 0;
            }
            hci_error(op, ev->data[3]);
            ev->unsupported = ev->data[3] == 0x01;
            errno = ev->unsupported ? EOPNOTSUPP : EIO;
            return -1;
        }
        if (ev->code == 0x0f && ev->len == 4 && ev->data[2] == packet[1] &&
            ev->data[3] == packet[2] && ev->data[0]) {
            hci_error(op, ev->data[0]);
            ev->unsupported = ev->data[0] == 0x01;
            errno = ev->unsupported ? EOPNOTSUPP : EIO;
            return -1;
        }
    }
    return -1;
}

#include "intel.inc"

// Команда с немедленным ответом Command Status, завершение приходит событием позже
static int command_status(int fd, unsigned op, const uint8_t *arg, unsigned len,
                          struct event *ev) {
    uint8_t packet[259] = {SYN_BTHCI_H4_COMMAND, (uint8_t)op, (uint8_t)(op >> 8), (uint8_t)len};
    int64_t until = milliseconds() + 3000;
    if (len) {
        memcpy(packet + 4, arg, len);
    }
    if (transfer(fd, packet, len + 4, 1, until)) {
        return -1;
    }
    while (!event_read(fd, ev, until)) {
        if (ev->code != 0x0f || ev->len != 4 || ev->data[2] != packet[1] ||
            ev->data[3] != packet[2]) {
            continue;
        }
        if (!ev->data[0]) {
            return 0;
        }
        hci_error(op, ev->data[0]);
        errno = ev->data[0] == 0x01 ? EOPNOTSUPP : EIO;
        return -1;
    }
    return -1;
}

// Найти завершённое имя в рекламных данных
static void adv_name(const uint8_t *data, unsigned len, char *out, size_t cap) {
    out[0] = 0;
    unsigned pos = 0;
    while (pos + 2 <= len) {
        unsigned field = data[pos];
        uint8_t type = data[pos + 1];
        if (!field || pos + 1 + field > len) {
            break;
        }
        if ((type == 0x08 || type == 0x09) && field > 1) {
            unsigned name = field - 1;
            if (name >= cap) {
                name = (unsigned)cap - 1;
            }
            // Имя устройства не должно разбивать строку списка или управлять терминалом
            for (unsigned i = 0; i < name; ++i) {
                uint8_t c = data[pos + 2 + i];
                out[i] = c < 32 || c == 127 ? ' ' : (char)c;
            }
            out[name] = 0;
            return;
        }
        pos += 1 + field;
    }
}

// Шесть байтов адреса в порядке, принятом в выводе Bluetooth
static void print_address(const uint8_t *a) {
    printf("%02x:%02x:%02x:%02x:%02x:%02x", a[5], a[4], a[3], a[2], a[1], a[0]);
}

// Передать результат интерфейсу без ожидания конца всего поиска
static void print_device(const struct bt_device *d) {
    print_address(d->address);
    if (d->cod) {
        printf("  cod %06x", d->cod);
    }
    if (d->rssi != 127) {
        printf("  %d dBm", d->rssi);
    }
    printf("  %s\n", d->name[0] ? d->name : "?");
    if (live) {
        fflush(stdout);
    }
}

// Объединить рекламу, ответ на активный запрос и сведения классического опроса
static void found_add(const uint8_t *address, int rssi, uint32_t cod, const char *name) {
    unsigned i = 0;
    while (i < found_count && memcmp(found[i].address, address, 6)) {
        ++i;
    }
    if (i == sizeof(found) / sizeof(found[0])) {
        return;
    }
    bool changed = i == found_count;
    if (changed) {
        ++found_count;
        memcpy(found[i].address, address, 6);
    }
    struct bt_device *d = &found[i];
    if (name && strlen(name) > strlen(d->name)) {
        snprintf(d->name, sizeof(d->name), "%s", name);
        changed = true;
    }
    if (cod && cod != d->cod) {
        d->cod = cod;
        changed = true;
    }
    if (!d->seen || rssi != 127) {
        d->rssi = (int8_t)rssi;
    }
    ++d->seen;
    if (live && changed) {
        print_device(d);
    }
}

struct scan_modes {
    bool classic, le, extended, write_scan;
};

// Прочитать режимы контроллера и поддержку BR/EDR Write Scan Enable
static int scan_capabilities(int fd, struct event *ev, struct scan_modes *modes, bool verbose) {
    if (command(fd, 0x1003, NULL, 0, ev)) {
        return -1;
    }
    if (ev->len != 12) {
        errno = EPROTO;
        return -1;
    }
    bool classic = !(ev->data[8] & 0x20);
    bool le = (ev->data[8] & 0x40) != 0;
    if (command(fd, 0x1002, NULL, 0, ev)) {
        return -1;
    }
    if (ev->len != 68) {
        errno = EPROTO;
        return -1;
    }
    bool write_scan = (ev->data[11] & 0x80) != 0;
    if (verbose) {
        printf("BR/EDR=%u LE=%u Write_Scan_Enable=%u\n", classic, le, write_scan);
    }
    modes->classic = classic;
    modes->le = le;
    modes->extended = le && (ev->data[4 + 37] & 0x60) == 0x60;
    modes->write_scan = classic && write_scan;
    return 0;
}

// Общий сброс и настройки приёма для штатной работы стека
static int host_init(int fd, struct event *ev, const char *name, uint8_t cod[3]) {
    if ((cod && command(fd, HCI_RESET, NULL, 0, ev)) ||
        command(fd, HCI_READ_LOCAL_VERSION, NULL, 0, ev) || ev->len < 12) {
        return -1;
    }

    printf("hci %u rev %04x lmp %u manufacturer %u subversion %04x\n",
           ev->data[4], ev->data[5] | (unsigned)ev->data[6] << 8, ev->data[7],
           ev->data[8] | (unsigned)ev->data[9] << 8,
           ev->data[10] | (unsigned)ev->data[11] << 8);

    if (command(fd, HCI_READ_BD_ADDR, NULL, 0, ev) || ev->len < 10) {
        return -1;
    }
    printf("bd_addr ");
    print_address(ev->data + 4);
    putchar('\n');

    struct scan_modes modes;
    if (scan_capabilities(fd, ev, &modes, true)) {
        return -1;
    }
    if (!cod) {
        return 0;
    }
    if (!modes.write_scan) {
        errno = EOPNOTSUPP;
        return -1;
    }

    static const uint8_t le_mask[8] = {0x1f, 0, 0, 0, 0, 0, 0, 0};
    const uint8_t inquiry_mode[] = {2};
    const uint8_t pairing[] = {1};
    const uint8_t le_host[] = {1, 1};
    uint8_t local_name[248] = {0};

    if (name) {
        size_t n = strlen(name);
        if (n > sizeof(local_name) - 1) {
            n = sizeof(local_name) - 1;
        }
        memcpy(local_name, name, n);
    }

    if (command(fd, HCI_SET_EVENT_MASK, event_mask, sizeof(event_mask), ev) ||
        command(fd, HCI_WRITE_INQUIRY_MODE, inquiry_mode, 1, ev) ||
        command(fd, HCI_WRITE_PAIRING, pairing, 1, ev) ||
        command(fd, HCI_WRITE_LE_HOST, le_host, 2, ev) ||
        command(fd, HCI_LE_SET_EVENT_MASK, le_mask, 8, ev) ||
        (name && command(fd, HCI_WRITE_NAME, local_name, sizeof(local_name), ev)) ||
        command(fd, HCI_WRITE_CLASS, cod, 3, ev)) {
        return -1;
    }

    return 0;
}

// Сведения об адаптере и контроллере
static int cmd_info(int fd) {
    struct syn_bthci_info info = {.version = SYN_BTHCI_ABI_VERSION};
    if (!ioctl(fd, SYN_BTHCI_IOCTL_INFO, &info)) {
        printf("usb %04x:%04x speed %u interface %u eps evt=%02x acl=%02x/%02x\n",
               info.vendor, info.product, info.speed, info.interface,
               info.event_endpoint, info.acl_in_endpoint, info.acl_out_endpoint);
    }
    struct event ev;
    return host_init(fd, &ev, NULL, NULL);
}

// Включить прослушивание входящих подключений и видимость для поиска
static int cmd_up(int fd, const char *name, int speaker, bool discoverable) {
    struct event ev;
    uint8_t cod[3] = {0x0c, 0x01, 0x00};
    if (speaker == 1) {
        // Класс устройства Audio/Video Loudspeaker со службами Rendering и Audio
        cod[0] = 0x18;
        cod[1] = 0x04;
        cod[2] = 0x06;
    } else if (speaker == 2) {
        // Audio/Video Headset: Rendering, Capturing, Audio и Telephony
        cod[0] = 0x04;
        cod[1] = 0x04;
        cod[2] = 0x4e;
    }
    if (host_init(fd, &ev, name, cod)) {
        return -1;
    }
    const uint8_t enable[] = {discoverable ? 0x03 : 0x02};
    if (command(fd, HCI_WRITE_SCAN_ENABLE, enable, 1, &ev)) {
        return -1;
    }
    puts(discoverable ? "adapter is up: inquiry and page scan enabled" :
                        "adapter is up: page scan enabled, not discoverable");
    return 0;
}

// Выключить прослушивание
static int cmd_down(int fd) {
    struct event ev;
    // Для отключения сканирования нужен ответ самой команды Write Scan Enable.
    // Отказ Read Local Supported Features не определяет поддержку этой команды.
    const uint8_t disable[] = {0};
    if (command(fd, HCI_WRITE_SCAN_ENABLE, disable, 1, &ev)) {
        return ev.unsupported ? -EOPNOTSUPP : -1;
    }
    puts("adapter is down");
    return 0;
}

// Только сброс контроллера
static int cmd_reset(int fd) {
    struct event ev;
    return command(fd, HCI_RESET, NULL, 0, &ev);
}

// Проверить число записей и выбрать разметку по ответу контроллера
// Оба варианта Inquiry Result with RSSI встречаются у реальных контроллеров
static int classic_report(const struct event *ev) {
    if (ev->code != 0x02 && ev->code != 0x22 && ev->code != 0x2f) {
        return 0;
    }

    if (!ev->len || !ev->data[0]) {
        return EPROTO;
    }

    unsigned count = ev->data[0];
    unsigned stride = ((unsigned)ev->len - 1) / count;
    if (count * stride + 1 != ev->len ||
        (ev->code == 0x02 && stride != 14) ||
        (ev->code == 0x22 && stride != 14 && stride != 15) ||
        (ev->code == 0x2f && (count != 1 || stride < 14))) {
        return EPROTO;
    }

    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *p = ev->data + 1 + stride * i;
        unsigned offset = (ev->code == 0x02 || (ev->code == 0x22 && stride == 15)) ? 9 : 8;
        uint32_t cod = p[offset] | ((uint32_t)p[offset + 1] << 8) | ((uint32_t)p[offset + 2] << 16);
        int rssi = ev->code == 0x02 ? 127 : (int)(int8_t)p[offset + 5];
        char name[64] = {0};
        if (ev->code == 0x2f) {
            adv_name(p + 14, stride - 14, name, sizeof(name));
        }
        found_add(p, rssi, cod, name);
    }
    return 0;
}

// В обычной рекламе RSSI завершает запись, в расширенной он стоит перед данными
static int le_report(const struct event *ev) {
    if (ev->code != 0x3e || !ev->len || (ev->data[0] != 2 && ev->data[0] != 0x0d)) {
        return 0;
    }
    if (ev->len < 2 || !ev->data[1]) {
        return EPROTO;
    }

    bool ext = ev->data[0] == 0x0d;
    unsigned header = ext ? 24 : 10;
    unsigned pos = 2;
    for (unsigned i = 0; i < ev->data[1]; ++i) {
        if (pos + header > ev->len) {
            return EPROTO;
        }
        const uint8_t *p = ev->data + pos;
        unsigned size = p[ext ? 23 : 8];
        if (pos + header + size > ev->len) {
            return EPROTO;
        }
        pos += header + size;

        // Анонимная реклама не задаёт адрес, фрагмент не задаёт полное имя
        if (ext && p[2] == 0xff) {
            continue;
        }
        char name[64] = {0};
        if (!ext || !(p[0] & 0x60)) {
            adv_name(p + (ext ? 24 : 9), size, name, sizeof(name));
        }
        found_add(p + (ext ? 3 : 2), (int)(int8_t)p[ext ? 13 : 9 + size], 0, name);
    }
    return pos == ev->len ? 0 : EPROTO;
}

// Выбрать форматы команд и маски событий по поддержке контроллера
static int cmd_scan(int fd, unsigned seconds, bool active, bool extended) {
    struct event ev;
    const uint8_t config[] = {active, 0x20, 0, 0x20, 0, 0, 0};
    const uint8_t ext_config[] = {0, 0, 1, active, 0x20, 0, 0x20, 0};
    unsigned duration = seconds * 100;
    const uint8_t enable[] = {1, 1, (uint8_t)duration, (uint8_t)(duration >> 8), 0, 0};
    const uint8_t disable[6] = {0};
    const uint8_t le_mask[] = {0x1f, extended ? 0x10 : 0, extended ? 1 : 0, 0, 0, 0, 0, 0};
    unsigned opcode = extended ? HCI_LE_EXT_SCAN_ENABLE : HCI_LE_SET_SCAN_ENABLE;
    unsigned length = extended ? 6 : 2;

    if (command(fd, HCI_LE_SET_EVENT_MASK, le_mask, sizeof(le_mask), &ev) ||
        command(fd, extended ? HCI_LE_EXT_SCAN_PARAMS : HCI_LE_SET_SCAN_PARAMS,
                extended ? ext_config : config, extended ? sizeof(ext_config) : sizeof(config), &ev) ||
        command(fd, opcode, enable, length, &ev)) {
        return -1;
    }

    // Расширенный запрос сам выключается по таймеру контроллера
    // Дадим USB доставить Scan Timeout, чтобы не послать встречную команду выключения
    int64_t until = milliseconds() + (int64_t)seconds * 1000 + (extended ? 300 : 0);
    int failure = 0;
    bool stopped = false;
    while (milliseconds() < until) {
        if (event_read(fd, &ev, until)) {
            failure = errno == ETIMEDOUT ? 0 : errno;
            break;
        }
        if (extended && ev.code == 0x3e && ev.len == 1 && ev.data[0] == 0x11) {
            stopped = true;
            break;
        }
        failure = le_report(&ev);
        if (failure) {
            break;
        }
    }

    // Не оставлять сканирование включённым при ошибке разбора отчёта
    if (!stopped && command(fd, opcode, disable, length, &ev) && !failure) {
        return -1;
    }
    if (failure) {
        errno = failure;
        return -1;
    }
    return 0;
}

// Активный опрос классических устройств BR/EDR
static int cmd_inquiry(int fd, unsigned seconds) {
    struct event ev;
    unsigned units = (seconds * 100 + 127) / 128;
    const uint8_t inquiry[] = {0x33, 0x8b, 0x9e, (uint8_t)units, 0};
    if (command_status(fd, HCI_INQUIRY, inquiry, sizeof(inquiry), &ev)) {
        return -1;
    }

    int64_t until = milliseconds() + units * 1280 + 3000;
    int failure;
    for (;;) {
        if (event_read(fd, &ev, until)) {
            failure = errno;
            break;
        }
        if (ev.code == 0x01) {
            if (ev.len != 1 || ev.data[0]) {
                if (ev.len == 1) {
                    fprintf(stderr, "btctl: discovery BR/EDR complete status=%02x\n", ev.data[0]);
                }
                errno = ev.len == 1 ? EIO : EPROTO;
                return -1;
            }
            return 0;
        }
        failure = classic_report(&ev);
        if (failure) {
            break;
        }
    }

    (void)command(fd, HCI_INQUIRY_CANCEL, NULL, 0, &ev);
    errno = failure;
    return -1;
}

// Двухрежимный контроллер использует общее радио. По очереди запускаем
// опрос LE и BR/EDR, сохраняя полученные данные при ошибке второй операции
static int discover(int fd, unsigned seconds, bool classic, bool le, bool active) {
    struct scan_modes modes;
    struct event ev;
    searching = true;
    if (scan_capabilities(fd, &ev, &modes, false) ||
        command(fd, HCI_SET_EVENT_MASK, event_mask, sizeof(event_mask), &ev)) {
        return -1;
    }

    le = le && modes.le;
    classic = classic && modes.classic;
    if (!classic && !le) {
        fprintf(stderr, "btctl: discovery unsupported BR/EDR=%d LE=%d\n", modes.classic, modes.le);
        errno = EOPNOTSUPP;
        return -1;
    }

    int failure = 0;
    if (le) {
        if (cmd_scan(fd, seconds, active, modes.extended)) {
            failure = errno;
        }
        fprintf(stderr, "btctl: discovery LE active=%d extended=%d devices=%u errno=%d\n",
                active, modes.extended, found_count, failure);
    }
    if (classic) {
        unsigned before = found_count;
        int err = cmd_inquiry(fd, seconds) ? errno : 0;
        fprintf(stderr, "btctl: discovery BR/EDR added=%u errno=%d\n", found_count - before, err);
        if (!failure) {
            failure = err;
        }
    }
    if (!live) {
        for (unsigned i = 0; i < found_count; ++i) {
            print_device(&found[i]);
        }
    }
    printf("%s devices: %u\n", le && classic ? "Bluetooth" : (le ? "LE" : "BR/EDR"), found_count);
    if (failure) {
        errno = failure;
        return -1;
    }
    return 0;
}

static int device_open(const char *path) {
    int fd = open(path, O_RDWR | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
    }
    return fd;
}

int main(int argc, char **argv) {
    const char *path = BT_DEVICE;
    const char *name = "SynapseOS";
    const char *cmd = NULL;
    unsigned seconds = 8;
    int speaker = 0;
    bool discoverable = true;
    bool active = false;

    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--dev") && i + 1 < argc) {
            path = argv[++i];
        } else if (!strcmp(argv[i], "--name") && i + 1 < argc) {
            name = argv[++i];
        } else if (!strcmp(argv[i], "--active")) {
            active = true;
        } else if (!strcmp(argv[i], "--live")) {
            live = true;
        } else if (!strcmp(argv[i], "--speaker")) {
            speaker = 1;
        } else if (!strcmp(argv[i], "--headset")) {
            speaker = 2;
        } else if (!strcmp(argv[i], "--connect-only")) {
            discoverable = false;
        } else if (!strcmp(argv[i], "--time") && i + 1 < argc) {
            seconds = (unsigned)strtoul(argv[++i], NULL, 10);
            if (!seconds || seconds > 60) {
                seconds = 8;
            }
        } else if (!cmd) {
            cmd = argv[i];
        }
    }

    if (!cmd) {
        fputs("Usage: btctl [--dev PATH] info | "
              "up [--name NAME] [--speaker|--headset] [--connect-only] | "
              "down | reset | {discover,scan,inquiry} [--time SEC] [--active] [--live]\n", stderr);
        return 2;
    }

    int fd = device_open(path);
    if (fd < 0) {
        return 1;
    }

    struct syn_bthci_info info = {.version = SYN_BTHCI_ABI_VERSION};
    if (ioctl(fd, SYN_BTHCI_IOCTL_INFO, &info) == 0 &&
        info.vendor == 0x8087 && info.product == 0x0033) {
        adapter_deadline = milliseconds() + 75000;
        if (intel_prepare(fd, !strcmp(cmd, "up")) != 0) {
            int err = errno;
            perror("btctl: Intel");
            close(fd);
            if (err == EOPNOTSUPP || err == ENOENT || err == EPROTO || err == EBADMSG) {
                return BT_NOT_READY;
            }
            return 1;
        }
        if (strcmp(cmd, "up")) {
            adapter_deadline = 0;
        }
    }

    int result;
    if (!strcmp(cmd, "info")) {
        result = cmd_info(fd);
    } else if (!strcmp(cmd, "up")) {
        result = cmd_up(fd, name, speaker, discoverable);
    } else if (!strcmp(cmd, "down")) {
        result = cmd_down(fd);
    } else if (!strcmp(cmd, "reset")) {
        result = cmd_reset(fd);
    } else if (!strcmp(cmd, "scan") || !strcmp(cmd, "inquiry") || !strcmp(cmd, "discover")) {
        result = discover(fd, seconds, strcmp(cmd, "scan") != 0, strcmp(cmd, "inquiry") != 0, active);
    } else {
        fprintf(stderr, "btctl: unknown command %s\n", cmd);
        result = -1;
        errno = EINVAL;
    }

    if (result) {
        perror("btctl");
    }
    close(fd);
    if (result == -EOPNOTSUPP && !strcmp(cmd, "down")) {
        return BT_DOWN_UNSUPPORTED;
    }

    return result ? 1 : 0;
}
