/*
    intel.inc: Загрузка подписанного RAM-образа Intel Bluetooth через HCI
    Автор: Елчинян Арен Артурович, 2026
    Архитектура: x86_64, ABI: SynapseOS HCI H4
    Описание: Intel Read Version TLV, Secure Send и проверка запуска
    Подсистема: Bluetooth, btctl
    Первое изменение: 22.12.2026
    Доступ: общедоступный
*/

// Последовательность команд соответствует Intel USB из drivers/bluetooth/
// btintel.c и btusb.c Linux 6.12. Загрузчик самого контроллера проверяет
// подпись SFI. Образ исполняется из RAM, команды записи NVM не используются.
#define INTEL_READ_VERSION 0xfc05u
#define INTEL_SECURE_SEND 0xfc09u
#define INTEL_DDC 0xfc8bu
#define INTEL_IMAGE_BOOT 1u
#define INTEL_IMAGE_OP 3u
#define INTEL_SFI_HEADER (644u + 320u)
#define INTEL_DIR "/lib/firmware/intel"

struct intel_version {
    uint32_t cnvi_top, cnvr_top, cnvi_bt;
    uint8_t image, engine, limited;
};

struct intel_file {
    uint8_t *bytes;
    size_t size;
};

static uint32_t intel_u32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static unsigned intel_part(uint32_t top) {
    unsigned code = ((top & 0xfffu) << 4) | ((top >> 24) & 15u);
    return ((code & 255u) << 8) | (code >> 8);
}

static int intel_version_parse(struct intel_version *v, const uint8_t *p, size_t size) {
    uint64_t seen = 0;
    *v = (struct intel_version){0};
    while (size) {
        if (size < 2 || p[1] > size - 2) {
            goto invalid;
        }
        unsigned type = p[0], n = p[1];
        const uint8_t *val = p + 2;
        if (type == 0x10 || type == 0x11 || type == 0x12 ||
            type == 0x1c || type == 0x2e || type == 0x2f) {
            uint64_t bit = UINT64_C(1) << type;
            if ((seen & bit) || n != (type <= 0x12 ? 4u : 1u)) {
                goto invalid;
            }
            seen |= bit;
            switch (type) {
            case 0x10:
                v->cnvi_top = intel_u32(val);
                break;
            case 0x11:
                v->cnvr_top = intel_u32(val);
                break;
            case 0x12:
                v->cnvi_bt = intel_u32(val);
                break;
            case 0x1c:
                v->image = val[0];
                break;
            case 0x2e:
                v->limited = val[0];
                break;
            case 0x2f:
                v->engine = val[0];
                break;
            }
        }
        p += n + 2;
        size -= n + 2;
    }
    if (!v->image || !v->cnvi_top || !v->cnvr_top || !v->cnvi_bt ||
        (v->image == INTEL_IMAGE_BOOT && !(seen & (UINT64_C(1) << 0x2f)))) {
        goto invalid;
    }
    return 0;
invalid:
    errno = EPROTO;
    return -1;
}

static int intel_version_read(int fd, struct intel_version *v) {
    const uint8_t all = 0xff;
    struct event ev;
    if (command(fd, INTEL_READ_VERSION, &all, 1, &ev)) {
        return -1;
    }
    if (intel_version_parse(v, ev.data + 4, ev.len - 4)) {
        fprintf(stderr, "Intel Read Version: invalid TLV, length=%u\n", ev.len - 4);
        return -1;
    }
    fprintf(stderr, "Intel Bluetooth: image=%02x cnvi_bt=%08x part=%04x-%04x sbe=%u limited=%u\n",
            v->image, v->cnvi_bt, intel_part(v->cnvi_top), intel_part(v->cnvr_top),
            v->engine, v->limited);
    return 0;
}

// Всегда читаем локальный файл целиком до первого Secure Send.
static int intel_read_file(struct intel_file *file, const struct intel_version *v,
                           const char *suffix, size_t limit) {
    char path[96];
    snprintf(path, sizeof(path), INTEL_DIR "/ibt-%04x-%04x.%s",
             intel_part(v->cnvi_top), intel_part(v->cnvr_top), suffix);
    fprintf(stderr, "Intel Bluetooth: firmware %s\n", path);
    int input = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (input < 0) {
        return -1;
    }
    struct stat st;
    if (fstat(input, &st) < 0) {
        goto fail;
    }
    if (!S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > limit) {
        errno = EBADMSG;
        goto fail;
    }
    file->size = (size_t)st.st_size;
    file->bytes = malloc(file->size);
    if (!file->bytes) {
        goto fail;
    }
    size_t n = 0;
    while (n < file->size) {
        if (adapter_deadline && milliseconds() >= adapter_deadline) {
            errno = ETIMEDOUT;
            goto fail;
        }
        ssize_t got = read(input, file->bytes + n, file->size - n);
        if (got < 0 && errno == EINTR) {
            continue;
        }
        if (got <= 0) {
            if (!got) {
                errno = EIO;
            }
            goto fail;
        }
        n += (size_t)got;
    }
    return close(input);
fail: {
        int err = errno;
        close(input);
        errno = err;
        return -1;
    }
}

// Отделяем проверку целостности записей от передачи. Внутренние команды
// SFI передаются контроллеру только как подписанные данные, не как HCI.
static int intel_validate(const struct intel_file *sfi, const struct intel_file *ddc,
                          uint8_t address[4]) {
    const uint8_t *p = sfi->bytes;
    bool found = false;
    if (sfi->size <= INTEL_SFI_HEADER || (sfi->size & 3) || intel_u32(p + 8) != 0x10000 ||
        p[644] != 6 || intel_u32(p + 652) != 0x20000) {
        goto bad;
    }
    for (size_t i = INTEL_SFI_HEADER; i < sfi->size;) {
        if (sfi->size - i < 3 || p[i + 2] > sfi->size - i - 3) {
            goto bad;
        }
        if (p[i] == 0x0e && p[i + 1] == 0xfc) {
            if (found || p[i + 2] < 7) {
                goto bad;
            }
            memcpy(address, p + i + 3, 4);
            found = true;
        }
        i += 3u + p[i + 2];
    }
    if (!found) {
        goto bad;
    }
    for (size_t i = 0; i < ddc->size;) {
        size_t n = 1u + ddc->bytes[i];
        if (n < 3 || n > 255 || n > ddc->size - i) {
            goto bad;
        }
        i += n;
    }
    return 0;
bad:
    errno = EBADMSG;
    return -1;
}

// У последнего фрагмента возможны оба порядка получения Command Complete
// и Vendor Secure Send Result. Подтверждение всех предыдущих обязательно.
static int intel_fragment(int fd, uint8_t kind, const uint8_t *p, size_t size,
                          bool last, int64_t deadline) {
    while (size) {
        size_t n = size > 252 ? 252 : size;
        uint8_t request[257] = {SYN_BTHCI_H4_COMMAND, 0x09, 0xfc, (uint8_t)(n + 1), kind};
        memcpy(request + 5, p, n);
        bool final = last && n == size;
        bool complete = false, verified = false;
        int64_t until = milliseconds() + (final ? 5000 : 2000);
        if (deadline < until) {
            until = deadline;
        }
        if (transfer(fd, request, n + 5, 1, until)) {
            return -1;
        }
        while (!complete || (final && !verified)) {
            struct event ev;
            if (event_read(fd, &ev, until)) {
                return -1;
            }
            const uint8_t *a = ev.data;
            if (ev.code == 0x0e && ev.len >= 4 && a[1] == 9 && a[2] == 0xfc) {
                if (a[3] || complete) {
                    fprintf(stderr, "Intel Secure Send: command status=%02x\n", a[3]);
                    errno = EIO;
                    return -1;
                }
                complete = true;
            } else if (ev.code == 0x0f && ev.len == 4 && a[2] == 9 && a[3] == 0xfc && a[0]) {
                fprintf(stderr, "Intel Secure Send: status=%02x\n", a[0]);
                errno = EIO;
                return -1;
            } else if (ev.code == 0xff && ev.len && a[0] == 6) {
                if (ev.len != 5 || !final || verified || a[1] || a[4]) {
                    fprintf(stderr, "Intel Secure Send: firmware rejected or invalid result\n");
                    errno = EBADMSG;
                    return -1;
                }
                verified = true;
            }
        }
        p += n;
        size -= n;
    }
    return 0;
}

static int intel_download(int fd, const struct intel_file *sfi, uint8_t engine) {
    int64_t deadline = milliseconds() + 60000;
    const uint8_t *header = sfi->bytes + (engine ? 644 : 0);
    size_t block = engine ? 96 : 256;
    size_t signature = engine ? 224 : 388;
    if (intel_fragment(fd, 0, header, 128, false, deadline) ||
        intel_fragment(fd, 3, header + 128, block, false, deadline) ||
        intel_fragment(fd, 2, header + signature, block, false, deadline)) {
        return -1;
    }
    // Границы команд и кратность четырём проверены до начала передачи.
    size_t start = INTEL_SFI_HEADER;
    for (size_t i = start; i < sfi->size;) {
        i += 3u + sfi->bytes[i + 2];
        if ((i - start) % 4 == 0) {
            if (intel_fragment(fd, 1, sfi->bytes + start, i - start, i == sfi->size, deadline)) {
                fprintf(stderr, "Intel Secure Send: failed at %zu/%zu\n", start, sfi->size);
                return -1;
            }
            start = i;
        }
    }
    fprintf(stderr, "Intel Secure Send: controller accepted %zu bytes\n", sfi->size);
    return 0;
}

// Intel Soft Reset не обязан возвращать Command Complete. Ожидаем настоящее
// уведомление Bootup и затем независимо читаем тип исполняемого образа.
static int intel_boot(int fd, const uint8_t address[4]) {
    uint8_t reset[12] = {SYN_BTHCI_H4_COMMAND, 0x01, 0xfc, 8, 0, 1, 0, 1};
    memcpy(reset + 8, address, 4);
    int64_t until = milliseconds() + 5000;
    if (transfer(fd, reset, sizeof(reset), 1, until)) {
        return -1;
    }
    struct event ev;
    while (!event_read(fd, &ev, until)) {
        const uint8_t *a = ev.data;
        if (ev.code == 0xff && ev.len && a[0] == 2) {
            if (ev.len != 7 || a[1] != 0) {
                errno = EPROTO;
                return -1;
            }
            fprintf(stderr, "Intel Bootup: source=%u reason=%u ddc=%u\n", a[3], a[5], a[6]);
            return 0;
        }
        if ((ev.code == 0x0f && ev.len == 4 && a[2] == 1 && a[3] == 0xfc && a[0]) ||
            (ev.code == 0x0e && ev.len >= 4 && a[1] == 1 && a[2] == 0xfc && a[3])) {
            errno = EIO;
            return -1;
        }
    }
    return -1;
}

static int intel_start(int fd, const struct intel_version *v, const struct intel_file *sfi,
                       const struct intel_file *ddc) {
    uint8_t address[4] = {0};
    if (intel_validate(sfi, ddc, address) ||
        ioctl(fd, SYN_BTHCI_IOCTL_BULK_COMMAND, (unsigned long)INTEL_SECURE_SEND)) {
        return -1;
    }
    int failed = intel_download(fd, sfi, v->engine) || intel_boot(fd, address);
    int err = errno;
    if (ioctl(fd, SYN_BTHCI_IOCTL_BULK_COMMAND, 0ul)) {
        fprintf(stderr, "Intel Bluetooth: bulk transport restore failed\n");
        return -1;
    }
    if (failed) {
        errno = err;
        return -1;
    }
    struct intel_version operational;
    if (intel_version_read(fd, &operational)) {
        return -1;
    }
    if (operational.image != INTEL_IMAGE_OP || operational.cnvi_top != v->cnvi_top ||
        operational.cnvr_top != v->cnvr_top) {
        errno = EPROTO;
        return -1;
    }
    struct event ev;
    for (size_t i = 0; i < ddc->size;) {
        unsigned n = 1u + ddc->bytes[i];
        if (command(fd, INTEL_DDC, ddc->bytes + i, n, &ev)) {
            return -1;
        }
        i += n;
    }
    fprintf(stderr, "Intel Bluetooth: operational firmware, DDC applied\n");
    return 0;
}

static int intel_prepare(int fd, bool enable) {
    struct intel_version v;
    // Предыдущая попытка могла прерваться до возврата транспорта к ACL.
    if (enable && ioctl(fd, SYN_BTHCI_IOCTL_FLUSH, 0ul)) {
        return -1;
    }
    if (intel_version_read(fd, &v)) {
        return -1;
    }
    if (v.image == INTEL_IMAGE_OP) {
        return 0;
    }
    if (v.image != INTEL_IMAGE_BOOT || !enable) {
        fprintf(stderr, "Intel Bluetooth: no operational image, RAM download requires btctl up\n");
        errno = EOPNOTSUPP;
        return -1;
    }
    unsigned variant = (v.cnvi_bt >> 16) & 0x3f;
    if (((v.cnvi_bt >> 8) & 255) != 0x37 || variant < 0x17 || variant == 0x1a ||
        variant > 0x1d || v.engine > 1 || v.limited) {
        fprintf(stderr, "Intel Bluetooth: unsupported bootloader\n");
        errno = EOPNOTSUPP;
        return -1;
    }
    struct intel_file sfi = {0}, ddc = {0};
    int failed = intel_read_file(&sfi, &v, "sfi", 2u * 1024u * 1024u) ||
                 intel_read_file(&ddc, &v, "ddc", 64u * 1024u) || intel_start(fd, &v, &sfi, &ddc);
    int err = errno;
    free(sfi.bytes);
    free(ddc.bytes);
    errno = err;
    return failed ? -1 : 0;
}
