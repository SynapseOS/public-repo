// common.c: Общие операции пакетного менеджера
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: Linux (ELF64)
//
// Работа с путями, метаданными, JSON и контрольными суммами
// Подсистема: пакетный менеджер setup
// Первое изменение в истории Git: 11.10.2026
// Последнее изменение: 14.12.2026
// Доступ: общедоступный

#include "setup.h"
#include <mbedtls/sha256.h>
#include <stdarg.h>
const char *root = "";
jmp_buf failure;
void fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "setup: ");
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "\n");
    longjmp(failure, 1);
}
void path(char *out, const char *s) {
    if (snprintf(out, 4096, "%s/%s", root, *s == '/' ? s + 1 : s) >= 4096) {
        fail("path too long");
    }
}
void join_path(char *out, size_t cap, const char *parent, const char *leaf) {
    size_t a = strlen(parent), b = strlen(leaf);
    if (a + 1 + b >= cap) {
        fail("path too long");
    }
    memcpy(out, parent, a);
    out[a] = '/';
    memcpy(out + a + 1, leaf, b + 1);
}
int valid_name(const char *s) {
    if (!*s || strlen(s) >= 64) {
        return 0;
    }

    for (; *s; s++) {
        if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') ||
              strchr("-_.", *s))) {
            return 0;
        }
    }
    return 1;
}
// Разрешены только индекс и файлы конкретного ABI, без произвольных путей подсистем.
static int linuxkpi_path(const char *package, const char *path) {
    static const char prefix[] = "subsys/linuxkpi/mods/6.12.121+deb13-amd64/";
    static const char parts[] = "linuxkpi-modules-";
    if (!strcmp(path, "sbin/modprobe")) {
        return !strcmp(package, "linuxkpi");
    }
    if (strncmp(path, prefix, sizeof prefix - 1)) {
        return 0;
    }
    path += sizeof prefix - 1;
    if (!strcmp(path, "linuxkpi.dep")) {
        return !strcmp(package, "linuxkpi-modules");
    }
    if (strncmp(package, parts, sizeof parts - 1) || strlen(package) != sizeof parts + 1 ||
        strspn(package + sizeof parts - 1, "0123456789") != 2 || strncmp(path, "kernel/", 7)) {
        return 0;
    }
    path += 7;
    size_t n = strspn(path, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
    return n && n <= 252 && !strcmp(path + n, ".ko");
}

int safe_path(const char *s) {
    if (!*s || *s == '/' || strlen(s) >= 512) {
        return 0;
    }

    for (const char *p = s; *p;) {
        const char *e = strchr(p, '/');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (!n || (n == 1 && p[0] == '.') || (n == 2 && !memcmp(p, "..", 2))) {
            return 0;
        }

        for (size_t i = 0; i < n; i++) {
            if ((unsigned char)p[i] <= 32 || (unsigned char)p[i] >= 127 ||
                strchr("\\\"", p[i])) {
                return 0;
            }
        }
        if (!e) {
            break;
        }
        p = e + 1;
        if (!*p) {
            return 0;
        }
    }
    return 1;
}
void mkdirs(const char *s) {
    char p[4096];
    if (strlen(s) >= sizeof p) {
        fail("path too long");
    }
    strcpy(p, s);
    for (char *q = p + 1;; q++) {
        if (*q != '/' && *q) {
            continue;
        }

        char c = *q;
        *q = 0;
        struct stat st;
        if (lstat(p, &st)) {
            if (errno != ENOENT || mkdir(p, 0755)) {
                fail("mkdir %s: %s", p, strerror(errno));
            }
        } else if (!S_ISDIR(st.st_mode)) {
            fail("directory component is not a directory: %s", p);
        }
        *q = c;
        if (!c) {
            break;
        }
    }
}
void sync_parent(const char *s) {
    char p[4096];
    strcpy(p, s);
    char *q = strrchr(p, '/');
    if (!q) {
        strcpy(p, ".");
    } else if (q == p) {
        q[1] = 0;
    } else {
        *q = 0;
    }

    int fd = open(p, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (fd < 0 || fsync(fd)) {
        fail("directory sync %s: %s", p, strerror(errno));
    }
    close(fd);
}
void write_bytes(const char *p, const void *data, size_t len, unsigned mode) {
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, mode);
    if (fd < 0) {
        fail("write %s: %s", p, strerror(errno));
    }

    size_t pos = 0;
    while (pos < len) {
        ssize_t n = write(fd, (const char *)data + pos, len - pos);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            close(fd);
            fail("write %s: %s", p, strerror(errno));
        }
        pos += n;
    }
    if (fchmod(fd, mode) || fsync(fd)) {
        close(fd);
        fail("sync %s: %s", p, strerror(errno));
    }
    if (close(fd)) {
        fail("close %s", p);
    }
}
char *read_bytes(const char *p, size_t limit, size_t *len) {
    int fd = open(p, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        fail("read %s: %s", p, strerror(errno));
    }

    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 ||
        (uint64_t)st.st_size > limit) {
        close(fd);
        fail("invalid or oversized file %s", p);
    }

    size_t size = st.st_size;
    char *b = malloc(size + 1);
    if (!b) {
        fail("out of memory");
    }

    size_t pos = 0;
    while (pos < size) {
        ssize_t n = read(fd, b + pos, size - pos);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            close(fd);
            free(b);
            fail("truncated file %s", p);
        }
        pos += n;
    }

    char extra;
    if (read(fd, &extra, 1) != 0) {
        fail("file changed %s", p);
    }
    close(fd);
    b[size] = 0;
    if (len) {
        *len = size;
    }
    return b;
}
static void copy_file_impl(const char *src, const char *dest, unsigned mode, int exclusive,
                           int sync_file) {
    int in = open(src, O_RDONLY | O_NOFOLLOW);
    if (in < 0) {
        fail("open %s: %s", src, strerror(errno));
    }

    int out = open(
        dest, O_WRONLY | O_CREAT | O_NOFOLLOW | (exclusive ? O_EXCL : O_TRUNC), mode);
    if (out < 0) {
        close(in);
        fail("create %s: %s", dest, strerror(errno));
    }

    char b[16384];
    ssize_t n;
    while ((n = read(in, b, sizeof b)) > 0) {
        size_t pos = 0;
        while (pos < (size_t)n) {
            ssize_t m = write(out, b + pos, n - pos);
            if (m < 0 && errno == EINTR) {
                continue;
            }
            if (m <= 0) {
                fail("copy %s", dest);
            }
            pos += m;
        }
    }
    if (n < 0 || fchmod(out, mode) || (sync_file && fsync(out))) {
        fail("copy/sync %s: %s", dest, strerror(errno));
    }
    close(in);
    if (close(out)) {
        fail("close %s", dest);
    }
}

void copy_file(const char *src, const char *dest, unsigned mode, int exclusive) {
    copy_file_impl(src, dest, mode, exclusive, 1);
}

void copy_file_unsynced(const char *src, const char *dest, unsigned mode, int exclusive) {
    copy_file_impl(src, dest, mode, exclusive, 0);
}
static void hex(const unsigned char *p, size_t n, char *s) {
    static const char h[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        s[2 * i] = h[p[i] >> 4];
        s[2 * i + 1] = h[p[i] & 15];
    }
    s[2 * n] = 0;
}
int unhex(const char *s, unsigned char *out, size_t len) {
    if (strlen(s) != 2 * len) {
        return -1;
    }

    for (size_t i = 0; i < len; i++) {
        unsigned v = 0;
        for (int j = 0; j < 2; j++) {
            char c = s[i * 2 + j];
            if (c >= '0' && c <= '9') {
                v = v * 16 + c - '0';
            } else if (c >= 'a' && c <= 'f') {
                v = v * 16 + c - 'a' + 10;
            } else {
                return -1;
            }
        }
        out[i] = v;
    }
    return 0;
}
void sha_bytes(const void *p, size_t n, char out[65]) {
    unsigned char h[32];
    if (mbedtls_sha256(p, n, h, 0)) {
        fail("SHA256 failed");
    }
    hex(h, 32, out);
}
void sha_file(const char *p, char out[65]) {
    int fd = open(p, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        fail("hash %s: %s", p, strerror(errno));
    }
    mbedtls_sha256_context c;
    mbedtls_sha256_init(&c);
    mbedtls_sha256_starts(&c, 0);
    char b[16384];
    ssize_t n;
    while ((n = read(fd, b, sizeof b)) > 0) {
        mbedtls_sha256_update(&c, (void *)b, n);
    }
    close(fd);
    if (n < 0) {
        fail("hash read %s", p);
    }

    unsigned char h[32];
    mbedtls_sha256_finish(&c, h);
    mbedtls_sha256_free(&c);
    hex(h, 32, out);
}
struct json *parse_json(const char *s, size_t len) {
    size_t capacity = len / 12 + 128;
    if (capacity < 512) {
        capacity = 512;
    }

    struct json *j;
    for (;;) {
        if (capacity > META_LIMIT || capacity > (SIZE_MAX - sizeof *j) / sizeof(struct json_token)) {
            fail("JSON token limit exceeded");
        }

        j = malloc(sizeof *j + capacity * sizeof(struct json_token));
        if (j == NULL) {
            fail("out of memory");
        }

        j->t = (struct json_token *)(j + 1);
        j->capacity = (int)capacity;
        if (json_parse(j, s, len) == 0) {
            break;
        }

        int full = j->count == j->capacity;
        free(j);
        if (!full) {
            fail("invalid JSON");
        }

        capacity *= 2;
    }

    for (int t = 0; t < j->count; t++) {
        if (j->t[t].type == J_OBJECT) {
            char a[128], b[128];
            for (int i = t + 1; i < j->t[t].next; i = j->t[i + 1].next) {
                if (json_string(j, i, a, sizeof a) < 0) {
                    fail("invalid JSON key");
                }

                for (int k = j->t[i + 1].next; k < j->t[t].next; k = j->t[k + 1].next) {
                    if (json_string(j, k, b, sizeof b) < 0 || !strcmp(a, b)) {
                        fail("duplicate JSON field %s", a);
                    }
                }
            }
        }
    }
    return j;
}
void object_fields(struct json *j, int t, const char *allowed) {
    if (t < 0 || j->t[t].type != J_OBJECT) {
        fail("expected JSON object");
    }

    char s[128];
    for (int i = t + 1; i < j->t[t].next; i = j->t[i + 1].next) {
        json_string(j, i, s, sizeof s);
        char test[132];
        snprintf(test, sizeof test, "|%s|", s);
        if (!strstr(allowed, test)) {
            fail("unsupported field %s", s);
        }
    }
}
void jstr(struct json *j, int t, const char *key, char *out, size_t cap) {
    if (json_string(j, json_get(j, t, key), out, cap) < 0) {
        fail("missing or invalid %s", key);
    }
}
uint64_t jnum(struct json *j, int t, const char *key) {
    int64_t v;
    if (json_integer(j, json_get(j, t, key), &v) || v < 0) {
        fail("missing or invalid %s", key);
    }
    return v;
}
static int array(struct json *j, int t, const char *s) {
    int n = json_get(j, t, s);
    if (n < 0 || j->t[n].type != J_ARRAY) {
        fail("expected array %s", s);
    }
    return n;
}
static void strings(struct json *j, int a, char *out, size_t stride, int *count,
                    int max) {
    *count = 0;
    for (int t = a + 1; t < j->t[a].next; t = j->t[t].next) {
        if (*count >= max || json_string(j, t, out + stride * (*count), stride) < 0) {
            fail("invalid list");
        }
        (*count)++;
    }
}
// За команду, конфигурацию и плагины sudo отвечает один пакет
int sudo_path(const char *path) {
    static const char *const roots[] = {
        "bin/sudo", "bin/sudoedit", "bin/visudo", "usr/bin/sudo", "usr/bin/sudoedit", "usr/bin/visudo",
        "etc/sudo.conf", "etc/sudoers", "etc/sudoers.d", "lib/sudo", "usr/lib/sudo", "usr/libexec/sudo",
        "usr/share/synapse/privileged-elf", "bin/synapse-temperatures"
    };
    for (size_t i = 0; i < sizeof roots / sizeof *roots; i++) {
        size_t n = strlen(roots[i]);
        if (!strncmp(path, roots[i], n) && (path[n] == 0 || path[n] == '/')) return 1;
    }
    return 0;
}

// Проверить права и владельца привилегированного файла с учётом автономного корня setup
int sudo_metadata(const struct file *file, const struct stat *st) {
    if (!sudo_path(file->path)) return 1;
    struct stat owner;
    uid_t uid = 0;
    if (*root && !stat(root, &owner)) uid = owner.st_uid;
    return (st->st_mode & 07777) == file->mode && st->st_uid == uid && (uid || st->st_gid == 0);
}

// Зарезервировать дерево доверенных ELF и проверить соответствие маркера установленной команде
static void privileged_elf(const struct package *p, enum package_origin origin) {
    static const char directory[] = "usr/share/synapse/privileged-elf";
    static const char empty_hash[] = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    const struct file *binary = NULL, *marker = NULL;
    for (int i = 0; i < p->nfile; i++) {
        const struct file *f = p->files + i;
        if (!strcmp(f->path, "usr/share/synapse") || !strcmp(f->path, directory))
            fail("reserved privileged executable directory");
        if ((!strcmp(p->name, "sudo") && !strcmp(f->path, "bin/sudo")) ||
            (!strcmp(p->name, "synapse-desktop") && !strcmp(f->path, "bin/synapse-temperatures"))) binary = f;
        if (!strncmp(f->path, directory, sizeof directory - 1) && f->path[sizeof directory - 1] == '/') {
            if (marker || (strcmp(p->name, "sudo") && strcmp(p->name, "synapse-desktop")) ||
                f->type || f->config || f->mode != 0644 ||
                f->size || strcmp(f->hash, empty_hash)) fail("invalid privileged executable marker");
            marker = f;
        }
    }
    if (strcmp(p->name, "sudo") && strcmp(p->name, "synapse-desktop")) return;
    if (origin == PackageSummary && !p->nfile) return;
    if (origin == PackageInstalled && !marker && !strcmp(p->version, "1.9.17-r1")) return;
    if (!marker && !binary && !strcmp(p->name, "synapse-desktop")) return;
    if (!binary || !marker || strcmp(marker->path + sizeof directory, binary->hash))
        fail("privileged executable marker must match the SHA-256");
}

// Сортируем указатели отдельно, порядок файлов подписанного манифеста нужен при сравнении пакетов
static int path_order(const void *left, const void *right) {
    return strcmp(*(const char *const *)left, *(const char *const *)right);
}

// В упорядоченном манифесте достаточно сравнить соседние записи
static void check_unique_paths(const struct package *package) {
    for (int i = 1; i < package->nfile; ++i) {
        int order = strcmp(package->files[i - 1].path, package->files[i].path);
        if (!order) fail("duplicate payload path");
        if (order < 0) continue;

        const char **paths = malloc((size_t)package->nfile * sizeof(*paths));
        if (!paths) fail("out of memory");
        for (int k = 0; k < package->nfile; ++k) paths[k] = package->files[k].path;
        qsort(paths, (size_t)package->nfile, sizeof(*paths), path_order);
        for (int k = 1; k < package->nfile; ++k) {
            if (!strcmp(paths[k - 1], paths[k])) {
                free(paths);
                fail("duplicate payload path");
            }
        }
        free(paths);
        return;
    }
}

struct package *parse_manifest(struct json *j, int t, enum package_origin origin) {
    object_fields(j, t,
                  "|format||name||version||description||kind||arch||abi||depends||"
                  "conflicts||files|");
    if (jnum(j, t, "format") != 1) {
        fail("unsupported package format");
    }

    struct package *p = calloc(1, sizeof *p);
    if (!p) {
        fail("out of memory");
    }
    jstr(j, t, "name", p->name, sizeof p->name);
    jstr(j, t, "version", p->version, sizeof p->version);
    jstr(j, t, "description", p->description, sizeof p->description);
    jstr(j, t, "kind", p->kind, sizeof p->kind);
    jstr(j, t, "arch", p->arch, sizeof p->arch);
    jstr(j, t, "abi", p->abi, sizeof p->abi);
    if (!valid_name(p->name)) {
        fail("invalid package name");
    }
    version_cmp(p->version, p->version);
    if (strcmp(p->kind, "tool") && strcmp(p->kind, "application") &&
        strcmp(p->kind, "library") && strcmp(p->kind, "kernel")) {
        fail("invalid package kind");
    }
    strings(j, array(j, t, "depends"), (char *)p->dep, sizeof p->dep[0], &p->ndep,
            MAXDEP);
    strings(j, array(j, t, "conflicts"), (char *)p->conflict, sizeof p->conflict[0],
            &p->nconf, MAXDEP);
    for (int i = 0; i < p->nconf; i++) {
        if (!valid_name(p->conflict[i])) {
            fail("invalid conflict name");
        }
    }

    int a = array(j, t, "files");
    if (j->t[a].children > MAXFILES) {
        fail("too many package files");
    }
    p->files = calloc(j->t[a].children ? j->t[a].children : 1, sizeof *p->files);
    if (!p->files) {
        fail("out of memory");
    }

    for (int k = a + 1; k < j->t[a].next; k = j->t[k].next) {
        if (p->nfile == MAXFILES) {
            fail("too many package files");
        }

        struct file *f = p->files + p->nfile++;
        object_fields(j, k, "|path||type||size||sha256||mode||config||target||migrate_from|");
        jstr(j, k, "path", f->path, sizeof f->path);
        char type[32];
        jstr(j, k, "type", type, sizeof type);
        if (!safe_path(f->path) || !strncmp(f->path, "lib/modules/", 12) ||
            (!strncmp(f->path, "synapse/modules/", 16) &&
             (strlen(f->path) < 21 || strcmp(f->path + strlen(f->path) - 4, ".skm"))) ||
            (!linuxkpi_path(p->name, f->path) && strncmp(f->path, "bin/", 4) && strncmp(f->path, "usr/bin/", 8) &&
             strncmp(f->path, "lib/", 4) && strncmp(f->path, "synapse/modules/", 16) && strcmp(f->path, "lib64/ld-linux-x86-64.so.2") &&
             strncmp(f->path, "usr/share/", 10) && strncmp(f->path, "usr/lib/", 8) &&
             strncmp(f->path, "usr/include/", 12) &&
             strncmp(f->path, "usr/libexec/", 12) && strncmp(f->path, "etc/", 4) &&
             strncmp(f->path, "synapse/s/", 10))) {
            fail("forbidden package path %s", f->path);
        }
        if (!strncmp(f->path, "etc/setup/", 10) ||
            !strcmp(f->path, "etc/settings.ini") ||
            !strcmp(f->path, "synapse/s/settings.ini") || !strcmp(f->path, "synapse/s/display.ini") ||
            !strncmp(f->path, "etc/dropbear/", 13) || !strcmp(f->path, "etc/shadow") ||
            !strcmp(f->path, "etc/passwd") ||
            !strcmp(f->path, "usr/share/setup/catalog.json") ||
            !strcmp(f->path, "usr/share/setup/catalog.json.new")) {
            fail("protected path %s", f->path);
        }
        uint64_t mode = jnum(j, k, "mode");
        int sudo_entry = sudo_path(f->path);
        if (sudo_entry && strcmp(p->name, "sudo") &&
            !(strcmp(p->name, "synapse-desktop") == 0 && !strcmp(f->path, "bin/synapse-temperatures")) &&
            !(strcmp(p->name, "synapse-desktop") == 0 &&
              !strncmp(f->path, "usr/share/synapse/privileged-elf/", 33)))
            fail("protected privileged path: %s", f->path);
        if ((mode > 0777 && !(mode == 04755 && !strcmp(type, "file") &&
            ((!strcmp(f->path, "bin/sudo") && !strcmp(p->name, "sudo")) ||
             (!strcmp(f->path, "bin/synapse-temperatures") && !strcmp(p->name, "synapse-desktop"))))) ||
            (sudo_entry && (mode & 0022)) ||
            (!strcmp(f->path, "bin/sudo") && (mode != 04755 || strcmp(type, "file"))) ||
            (!strcmp(f->path, "bin/synapse-temperatures") && (mode != 04755 || strcmp(type, "file"))) ||
            (!strcmp(f->path, "etc/sudoers") && (mode != 0440 || strcmp(type, "file")))) {
            fail("unsafe permissions");
        }
        f->mode = (unsigned)mode;
        f->size = jnum(j, k, "size");
        if (f->size > PACKAGE_LIMIT) {
            fail("file too large");
        }
        jstr(j, k, "sha256", f->hash, sizeof f->hash);
        unsigned char digest[32];
        if (unhex(f->hash, digest, 32)) {
            fail("invalid hash");
        }

        int conf = 0;
        if (json_boolean(j, json_get(j, k, "config"), &conf)) {
            fail("invalid config flag");
        }
        f->config = conf;
        if (!conf && !strcmp(f->path, "etc/sudoers")) fail("sudoers must be a configuration file");
        // Свои настройки SynapseOS хранятся в synapse/s, остальные в etc
        if (conf && strncmp(f->path, "etc/", 4) && strncmp(f->path, "synapse/s/", 10)) {
            fail("config outside etc and synapse/s");
        }
        // Перенос разрешён только для обычного файла конфигурации из etc или synapse/s
        if (json_get(j, k, "migrate_from") >= 0) {
            jstr(j, k, "migrate_from", f->migrate, sizeof f->migrate);

            if (!conf || strcmp(type, "file") || !safe_path(f->migrate) || !strcmp(f->migrate, f->path) ||
                (strncmp(f->migrate, "etc/", 4) && strncmp(f->migrate, "synapse/s/", 10)) ||
                !strncmp(f->migrate, "etc/setup/", 10) || !strncmp(f->migrate, "etc/dropbear/", 13) ||
                !strcmp(f->migrate, "etc/settings.ini") || !strcmp(f->migrate, "etc/shadow") ||
                !strcmp(f->migrate, "etc/passwd") || !strcmp(f->migrate, "etc/sudoers") ||
                !strcmp(f->migrate, "synapse/s/settings.ini") || !strcmp(f->migrate, "synapse/s/display.ini")) {
                fail("invalid migrate_from for %s", f->path);
            }
        }

        if (!strcmp(type, "file")) {
            f->type = 0;
        } else if (!strcmp(type, "directory")) {
            f->type = 1;
        } else {
            fail("unsupported payload type %s", type);
        }

    }
    check_unique_paths(p);
    privileged_elf(p, origin);
    p->manifest_len = j->t[t].end - j->t[t].start;
    p->manifest = strndup(j->text + j->t[t].start, p->manifest_len);
    return p;
}
struct package *parse_package(struct json *j, int t) {
    return parse_manifest(j, t, PackageArchive);
}

int package_same(struct package *a, struct package *b) {
    if (strcmp(a->name, b->name) || strcmp(a->version, b->version) ||
        strcmp(a->abi, b->abi) || strcmp(a->arch, b->arch) ||
        strcmp(a->kind, b->kind) || a->ndep != b->ndep || a->nconf != b->nconf ||
        a->nfile != b->nfile) {
        return 0;
    }

    for (int i = 0; i < a->ndep; i++) {
        if (strcmp(a->dep[i], b->dep[i])) {
            return 0;
        }
    }

    for (int i = 0; i < a->nconf; i++) {
        if (strcmp(a->conflict[i], b->conflict[i])) {
            return 0;
        }
    }

    for (int i = 0; i < a->nfile; i++) {
        struct file *f = a->files + i, *g = b->files + i;
        if (strcmp(f->path, g->path) || strcmp(f->hash, g->hash) ||
            f->mode != g->mode || f->size != g->size || f->config != g->config ||
            f->type != g->type) {
            return 0;
        }
    }
    return 1;
}
