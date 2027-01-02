// archive.c: Чтение файлов пакетного архива
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: Linux (ELF64)
//
// Проверка заголовков tar и извлечение содержимого пакета
// Подсистема: пакетный менеджер setup
// Первое изменение в истории Git: 11.10.2026
// Последнее изменение: 14.11.2026
// Доступ: общедоступный

#include "setup.h"
#include <mbedtls/sha256.h>
static uint64_t octal(const char *p, size_t n) {
    uint64_t v = 0;
    size_t i = 0;
    while (i < n && (p[i] == ' ' || p[i] == 0)) {
        i++;
    }

    for (; i < n && p[i] && p[i] != ' '; i++) {
        if (p[i] < '0' || p[i] > '7' || v > (UINT64_MAX >> 3)) {
            fail("invalid tar number");
        }
        v = v * 8 + p[i] - '0';
    }

    for (; i < n; i++) {
        if (p[i] && p[i] != ' ') {
            fail("invalid tar number padding");
        }
    }
    return v;
}
static int zeros(const unsigned char *p, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (p[i]) {
            return 0;
        }
    }
    return 1;
}

// Прочитать ограниченный диапазон без буфера размером со весь пакет
static int archive_pread(int fd, uint64_t offset, void *buffer, size_t size) {
    size_t done = 0;
    while (done < size) {
        ssize_t count = pread(fd, (unsigned char *)buffer + done, size - done, (off_t)(offset + done));
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return -1;
        }

        done += (size_t)count;
    }

    return 0;
}

enum { ARCHIVE_BUFFER_SIZE = 16 * 1024 };

struct archive_reader {
    int fd;
    uint64_t length;
    uint64_t buffered_offset;
    size_t buffered_size;
    unsigned char buffer[ARCHIVE_BUFFER_SIZE];
};

// Кэшировать последовательные чтения заголовков, данных и дополнений архива
static int archive_read_at(struct archive_reader *reader, uint64_t offset, void *buffer, size_t size) {
    if (offset > reader->length || size > reader->length - offset) {
        return -1;
    }

    unsigned char *output = buffer;
    while (size != 0) {
        if (offset < reader->buffered_offset || offset - reader->buffered_offset >= reader->buffered_size) {
            uint64_t start = offset - offset % ARCHIVE_BUFFER_SIZE;
            uint64_t remaining = reader->length - start;
            size_t fill = remaining < ARCHIVE_BUFFER_SIZE ? (size_t)remaining : ARCHIVE_BUFFER_SIZE;
            if (archive_pread(reader->fd, start, reader->buffer, fill) != 0) {
                return -1;
            }
            reader->buffered_offset = start;
            reader->buffered_size = fill;
        }

        size_t position = (size_t)(offset - reader->buffered_offset);
        size_t available = reader->buffered_size - position;
        size_t take = available < size ? available : size;
        memcpy(output, reader->buffer + position, take);
        output += take;
        offset += take;
        size -= take;
    }

    return 0;
}

// Проверить нулевое дополнение, включая весь остаток после двух конечных блоков
static int archive_zeros(struct archive_reader *reader, uint64_t offset, uint64_t size) {
    unsigned char buffer[4096];
    while (size != 0) {
        size_t count = size < sizeof(buffer) ? (size_t)size : sizeof(buffer);
        if (archive_read_at(reader, offset, buffer, count) != 0 || !zeros(buffer, count)) {
            return 0;
        }

        offset += count;
        size -= count;
    }

    return 1;
}

// Закрыть архив перед выходом из незавершённой транзакции
static void archive_reject(int fd, const char *message) {
    close(fd);
    fail("%s", message);
}

// Записать проверяемые блоки только в закрытый каталог незавершённой транзакции
static const char *archive_payload(struct archive_reader *reader, uint64_t offset, const struct file *file,
                                   const char *target) {
    unsigned char buffer[16384], hash[32], expected[32];
    const char *error = NULL;
    int output = -1;
    mbedtls_sha256_context context;
    mbedtls_sha256_init(&context);
    if (unhex(file->hash, expected, sizeof(expected)) != 0 || mbedtls_sha256_starts(&context, 0) != 0) {
        error = "invalid payload hash";
        goto done;
    }

    if (target != NULL) {
        output = open(target, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, file->mode);
        if (output < 0) {
            error = "cannot create staged payload";
            goto done;
        }
    }

    uint64_t remaining = file->size;
    while (remaining != 0) {
        size_t count = remaining < sizeof(buffer) ? (size_t)remaining : sizeof(buffer);
        if (archive_read_at(reader, offset, buffer, count) != 0 ||
            mbedtls_sha256_update(&context, buffer, count) != 0) {
            error = "truncated or unreadable payload";
            goto done;
        }

        size_t written = 0;
        while (output >= 0 && written < count) {
            ssize_t result = write(output, buffer + written, count - written);
            if (result < 0 && errno == EINTR) {
                continue;
            }
            if (result <= 0) {
                error = "cannot write staged payload";
                goto done;
            }

            written += (size_t)result;
        }

        offset += count;
        remaining -= count;
    }

    if (mbedtls_sha256_finish(&context, hash) != 0 || memcmp(hash, expected, sizeof(hash)) != 0) {
        error = "payload SHA256 mismatch";
        goto done;
    }
done:
    mbedtls_sha256_free(&context);
    if (output >= 0 && close(output) != 0 && error == NULL) {
        error = "cannot close staged payload";
    }
    if (error != NULL && target != NULL) {
        unlink(target);
    }

    return error;
}

// Прочитать локальный PAX-заголовок без изменения размера, типа или прав члена
static int archive_pax_path(const char *body, size_t size, char *path, size_t capacity) {
    size_t offset = 0;
    while (offset < size) {
        size_t cursor = offset;
        size_t length = 0;
        while (cursor < size && body[cursor] >= '0' && body[cursor] <= '9') {
            length = length * 10U + (size_t)(body[cursor++] - '0');
            if (length > size - offset) {
                return 0;
            }
        }

        size_t end = offset + length;
        if (cursor == offset || cursor + 3U >= end || body[cursor++] != ' ' || body[end - 1U] != '\n') {
            return 0;
        }
        const char *key = body + cursor;
        const char *equal = memchr(key, '=', end - cursor - 1U);
        if (equal == NULL) {
            return 0;
        }
        size_t key_len = (size_t)(equal - key);
        const char *value = equal + 1;
        size_t value_len = (size_t)(body + end - 1U - value);
        if (key_len == 4U && memcmp(key, "path", 4) == 0) {
            if (*path != 0 || value_len == 0 || value_len >= capacity || memchr(value, 0, value_len)) {
                return 0;
            }
            memcpy(path, value, value_len);
            path[value_len] = 0;
        } else {
            const char *const ignored[] = {"atime", "ctime", "mtime", "uname", "gname"};
            int known = 0;
            for (size_t i = 0; i < sizeof(ignored) / sizeof(ignored[0]); i++) {
                if (strlen(ignored[i]) == key_len && memcmp(key, ignored[i], key_len) == 0) {
                    known = 1;
                    break;
                }
            }
            if (!known) {
                return 0;
            }
        }
        offset = end;
    }
    return 1;
}

// Проверить каждый член tar без выделения памяти размером с архив или файл
void extract(struct package *p, const char *archive, const char *stage) {
    int fd = open(archive, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        fail("cannot open package archive");
    }

    struct stat info;
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0 ||
        (uint64_t)info.st_size > PACKAGE_LIMIT || (uint64_t)info.st_size != p->size || info.st_size % 512 != 0) {
        archive_reject(fd, "archive length mismatch");
    }

    size_t len = (size_t)info.st_size;
    struct archive_reader reader = {.fd = fd, .length = len};

    int seen[MAXFILES] = {0}, manifest = 0, ended = 0;
    size_t offset = 0;
    char extended[sizeof(p->files[0].path) + sizeof("payload/")];
    int extension = 0;
    mkdirs(stage);
    while (offset + 512 <= len) {
        unsigned char h[512];
        if (archive_read_at(&reader, offset, h, sizeof(h)) != 0) {
            archive_reject(fd, "truncated tar header");
        }
        if (zeros(h, 512)) {
            if (extension || offset + 1024 > len || !archive_zeros(&reader, offset, len - offset)) {
                archive_reject(fd, "invalid tar end marker");
            }
            ended = 1;
            break;
        }
        uint64_t sum = 0;
        for (int i = 0; i < 512; i++) {
            sum += (i >= 148 && i < 156) ? 32 : h[i];
        }
        if (sum != octal((void *)h + 148, 8)) {
            archive_reject(fd, "tar checksum mismatch");
        }
        int gnu = memcmp(h + 257, "ustar  \0", 8) == 0;
        if (!gnu && memcmp(h + 257, "ustar\0" "00", 8) != 0) {
            archive_reject(fd, "unsupported tar format");
        }
        uint64_t size = octal((void *)h + 124, 12), mode = octal((void *)h + 100, 8);
        if (size > PACKAGE_LIMIT || size > len - offset - 512 || (mode > 0777 && mode != 04755) ||
            octal((void *)h + 108, 8) || octal((void *)h + 116, 8)) {
            archive_reject(fd, "invalid tar metadata");
        }

        size_t padded = (size + 511) & ~(size_t)511;
        if (padded > len - offset - 512) {
            archive_reject(fd, "truncated tar padding");
        }
        if (!archive_zeros(&reader, offset + 512 + size, padded - size)) {
            archive_reject(fd, "nonzero tar padding");
        }

        if (h[156] == 'L' || h[156] == 'x') {
            char body[4096];
            if (mode > 0777 || !manifest || extension || size == 0 || size > sizeof(body) ||
                archive_read_at(&reader, offset + 512, body, (size_t)size) != 0) {
                archive_reject(fd, "invalid tar path extension");
            }
            extended[0] = 0;
            if (h[156] == 'L') {
                if (!gnu || memcmp(h, "././@LongLink", sizeof("././@LongLink")) != 0 ||
                    size < 2 || size > sizeof(extended) || body[size - 1U] != 0 ||
                    memchr(body, 0, (size_t)size - 1U)) {
                    archive_reject(fd, "invalid GNU tar long path");
                }
                memcpy(extended, body, (size_t)size);
            } else if (!archive_pax_path(body, (size_t)size, extended, sizeof(extended))) {
                archive_reject(fd, "invalid or unsupported PAX metadata");
            }
            extension = 1;
            offset += 512 + padded;
            continue;
        }

        char name[sizeof(extended)];
        if (extension && *extended != 0) {
            memcpy(name, extended, strlen(extended) + 1U);
        } else if (!gnu && h[345] != 0) {
            snprintf(name, sizeof(name), "%.155s/%.100s", (const char *)h + 345, (const char *)h);
        } else {
            snprintf(name, sizeof(name), "%.100s", (const char *)h);
        }
        extension = 0;

        int type = h[156] == '5' ? 1 : 0;
        if (h[156] != 0 && h[156] != '0' && h[156] != '5') {
            archive_reject(fd, "unsupported tar member type");
        }
        if (type && *name && name[strlen(name) - 1] == '/') {
            name[strlen(name) - 1] = 0;
        }
        const char *relative = strncmp(name, "payload/", 8) == 0 ? name + 8 : name;
        if (mode == 04755 && (type ||
            !((!strcmp(name, "payload/bin/sudo") && !strcmp(p->name, "sudo")) ||
              (!strcmp(name, "payload/bin/synapse-temperatures") && !strcmp(p->name, "synapse-desktop")))))
            archive_reject(fd, "unexpected privileged tar entry");
        if (!safe_path(relative)) {
            archive_reject(fd, "unsafe tar path");
        }
        if (!strcmp(name, "manifest.json")) {
            if (offset || manifest || type || size > META_LIMIT) {
                archive_reject(fd, "manifest must be the first regular tar member");
            }

            char *body = malloc((size_t)size + 1);
            if (body == NULL) {
                archive_reject(fd, "out of memory for package manifest");
            }
            if (archive_read_at(&reader, offset + 512, body, (size_t)size) != 0) {
                free(body);
                archive_reject(fd, "truncated package manifest");
            }
            body[size] = 0;
            struct json *j = parse_json(body, size);
            struct package *m = parse_package(j, 0);
            if (!package_same(p, m)) {
                archive_reject(fd, "manifest does not match signed index");
            }
            free(m->manifest);
            free(m->files);
            free(m);
            free(j);
            free(body);
            manifest = 1;
        } else {
            if (!manifest || strncmp(name, "payload/", 8)) {
                archive_reject(fd, "unexpected tar member");
            }

            int found = -1;
            for (int i = 0; i < p->nfile; i++) {
                if (!strcmp(name + 8, p->files[i].path)) {
                    found = i;
                }
            }
            if (found < 0 || seen[found]++) {
                archive_reject(fd, "undeclared or duplicate tar member");
            }

            struct file *f = p->files + found;
            if (f->type != type || f->size != size || f->mode != mode) {
                archive_reject(fd, "payload metadata mismatch");
            }

            char target[4096];
            if (!type) {
                snprintf(target, sizeof(target), "%s/f%d", stage, found);
            }

            const char *error = archive_payload(&reader, offset + 512, f, type ? NULL : target);
            if (error != NULL) {
                archive_reject(fd, error);
            }
        }

        offset += 512 + padded;
    }
    if (!ended || !manifest) {
        archive_reject(fd, "incomplete archive");
    }

    for (int i = 0; i < p->nfile; i++) {
        if (!seen[i]) {
            close(fd);
            fail("missing payload member %s", p->files[i].path);
        }
    }
    if (close(fd) != 0) {
        fail("cannot close package archive");
    }
}
