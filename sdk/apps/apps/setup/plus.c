// plus.c: Авторизация доступа к каналу Plus
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: Linux (ELF64)
//
// Обмен одноразового кода и хранение токена для запросов репозитория
// Подсистема: пакетный менеджер setup
// Первое изменение: до текущей уборки, исходная дата не установлена
// Последнее изменение: 14.10.2026
// Доступ: общедоступный

#include "setup.h"
#include "../common/tls/tls.h"
#include <ctype.h>
#define PLUS_PUBLIC_KEY                                                                \
    "c75b71dfe0a30feb893bb99a2285cb216b3b721898b91ff20dd9a79e4d87d5e0"
#include <strings.h>
#include <psa/crypto.h>
#include <mbedtls/platform_util.h>

struct device_state {
    unsigned char secret[32];
    uint64_t counter;
    char token_hash[65];
};

static struct device_state pending;

static void save_device(const struct device_state *state) {
    char file[4096], next[4096];
    path(file, "etc/setup/auth/plus.device");
    path(next, "etc/setup/auth/plus.device.next");
    if (!state) {
        if (unlink(file) && errno != ENOENT) fail("remove device key");
        if (unlink(next) && errno != ENOENT) fail("remove pending device key");
        return;
    }
    write_bytes(next, state, sizeof *state, 0600);
    if (rename(next, file)) fail("save Plus device state");
}

static void encode_hex(char *out, const unsigned char *data, size_t n) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) {
        *out++ = digits[data[i] >> 4];
        *out++ = digits[data[i] & 15];
    }
    *out = 0;
}

// Called after TLS initialization. Reserve the sequence before transmission.
// A lost request leaves a gap, never a reused sequence.
static void device_headers(char out[512], const char *token, int enroll,
                           const char *method, const char *target) {
    struct device_state state = {0};
    char digest[65], file[4096];
    sha_bytes(token, strlen(token), digest);
    if (!enroll) {
        path(file, "etc/setup/auth/plus.device");
        // Listing packages also checks entitlement and does not take the
        // transaction lock. Serialize all signed reads for the process lifetime.
        static int device_lock = -1;
        if (device_lock < 0 && !access(file, F_OK)) {
            char lock_file[4096];
            path(lock_file, "etc/setup/auth/plus.device.lock");
            int candidate = open(lock_file, O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
            if (candidate < 0 || flock(candidate, LOCK_EX | LOCK_NB)) {
                if (candidate >= 0) close(candidate);
                fail("another Plus client is active");
            }
            device_lock = candidate;
        }
        int fd = open(file, O_RDONLY | O_NOFOLLOW);
        if (fd < 0 && errno == ENOENT) return; // Pre-binding client.
        struct stat st;
        if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) ||
            st.st_uid != geteuid() || (st.st_mode & 066) || st.st_size != sizeof state ||
            read(fd, &state, sizeof state) != sizeof state || close(fd) ||
            memcmp(digest, state.token_hash, sizeof digest) ||
            !state.counter || state.counter >= 999999999999999999ULL)
            fail("invalid Plus device state; reconnect using setup auth");
    }
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t id = 0;
    psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attr, 256);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_HASH | (enroll ? PSA_KEY_USAGE_EXPORT : 0));
    psa_set_key_algorithm(&attr, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    size_t len;
    char first[160] = "";
    if (enroll) {
        unsigned char pub[65];
        char hex[131];
        if (psa_generate_key(&attr, &id) ||
            psa_export_key(id, state.secret, sizeof state.secret, &len) || len != 32 ||
            psa_export_public_key(id, pub, sizeof pub, &len) || len != 65)
            fail("cannot create Plus device key");
        encode_hex(hex, pub, sizeof pub);
        snprintf(first, sizeof first, "X-Plus-Key: %s\r\n", hex);
    } else if (psa_import_key(&attr, state.secret, sizeof state.secret, &id)) {
        fail("cannot load Plus device key");
    }
    psa_reset_key_attributes(&attr);
    unsigned char random[16], hash[32], signature[64];
    char nonce[33], sig[129], message[4608], hex[65];
    if (psa_generate_random(random, sizeof random)) fail("Plus random source unavailable");
    encode_hex(nonce, random, sizeof random);
    unsigned long long seq = ++state.counter;
    long long stamp = time(NULL);
    int n = snprintf(message, sizeof message, "plus-v1\n%s\n%s\n%s\n%llu\n%lld\n%s",
                     method, target, digest, seq, stamp, nonce);
    if (n < 0 || (size_t)n >= sizeof message) fail("Plus target too long");
    sha_bytes(message, n, hex);
    if (unhex(hex, hash, sizeof hash) ||
        psa_sign_hash(id, PSA_ALG_ECDSA(PSA_ALG_SHA_256), hash, sizeof hash,
                      signature, sizeof signature, &len) || len != sizeof signature)
        fail("cannot sign Plus request");
    psa_destroy_key(id);
    encode_hex(sig, signature, sizeof signature);
    snprintf(out, 512, "%sX-Plus-Proof: %llu.%lld.%s.%s\r\n", first, seq, stamp, nonce, sig);
    if (enroll) pending = state;
    else save_device(&state);
    mbedtls_platform_zeroize(&state, sizeof state);
}


// Читаем токен в этом процессе и не передаём его через argv, URL или журнал
static void account_fetch(const char *url, const char *dest, size_t limit,
                          const char *token_file, const char *code, int post) {
    if (strncmp(url, "https://", 8)) {
        fail("Plus requires HTTPS");
    }

    char credential[4096], ca[4096], host[256], port[6] = "443", authority[256],
                                                request[4096];
    char token[64];
    int fd = -1;
    if (code) {
        if (strlen(code) != 12 || strspn(code, "0123456789") != 12) {
            fail("invalid one-time login code");
        }
        strcpy(token, code);
    } else {
        path(credential, token_file);
        fd = open(credential, O_RDONLY | O_NOFOLLOW);
        struct stat st;
        // stat в SynapseOS добавляет биты исполнения
        // Проверяем запрет чтения и записи для остальных пользователей
        if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || (st.st_mode & 066) ||
            st.st_uid != geteuid()) {
            fail("setup credential must be an owned private regular file (0600)");
        }
        ssize_t count = read(fd, token, sizeof token - 1);
        close(fd);
        if (count <= 0 || count >= (ssize_t)sizeof token - 1) {
            fail("invalid setup credential");
        }
        token[count] = 0;
        while (count && (token[count - 1] == '\n' || token[count - 1] == '\r')) {
            token[--count] = 0;
        }
        if (count != 43) {
            fail("invalid setup credential");
        }

        for (int i = 0; i < count; i++) {
            if (!isalnum((unsigned char)token[i]) && token[i] != '_' &&
                token[i] != '-') {
                fail("invalid setup credential");
            }
        }
    }
    const char *slash = strchr(url + 8, '/');
    size_t n = slash ? (size_t)(slash - url - 8) : 0;
    if (!n || n >= sizeof host || strpbrk(url + 8, "@\\\r\n \t")) {
        fail("invalid Plus URL");
    }
    memcpy(host, url + 8, n);
    host[n] = 0;
    strcpy(authority, host);
    char *colon = strchr(host, ':');
    if (colon) {
        *colon++ = 0;
        char *end;
        errno = 0;
        unsigned long number = strtoul(colon, &end, 10);
        if (errno || *end || !number || number > 65535) {
            fail("invalid Plus HTTPS port");
        }
        snprintf(port, sizeof port, "%lu", number);
    }
    if (!*host || strchr(host, '[') || strchr(host, ']')) {
        fail("invalid Plus HTTPS host");
    }
    path(ca, "etc/ssl/certs/ca-certificates.crt");
    struct tls t;
    int rc = tls_init(&t, 0, ca, NULL);
    if (!rc) {
        rc = tls_connect(&t, host, port);
    }
    if (rc) {
        tls_free(&t);
        fail("Plus TLS verification/connection failed");
    }
    char proof[512] = "", receipt[33] = "";
    if (code || !strcmp(token_file, "etc/setup/auth/plus.token"))
        device_headers(proof, token, !!code, post ? "POST" : "GET", slash);
    n = snprintf(
        request, sizeof request,
        "%s %s HTTP/1.0\r\nHost: %s\r\nAuthorization: %s %s\r\nContent-Length: "
        "0\r\nAccept-Encoding: identity\r\nConnection: close\r\n%s\r\n",
        post ? "POST" : "GET", slash, authority, code ? "Code" : "Bearer", token, proof);
    memset(token, 0, sizeof token);
    if (n >= sizeof request || tls_write_all(&t, request, n)) {
        tls_free(&t);
        fail("Plus request failed");
    }
    memset(request, 0, sizeof request);
    char header[32768];
    size_t pos = 0;
    while (pos + 1 < sizeof header) {
        if (tls_read(&t, (unsigned char *)header + pos, 1) != 1) {
            break;
        }
        header[++pos] = 0;
        if (pos >= 4 && !memcmp(header + pos - 4, "\r\n\r\n", 4)) {
            break;
        }
    }
    if (pos < 4 || memcmp(header + pos - 4, "\r\n\r\n", 4)) {
        tls_free(&t);
        fail("invalid Plus response");
    }
    if (strncmp(header, "HTTP/1.0 200 ", 13) && strncmp(header, "HTTP/1.1 200 ", 13)) {
        tls_free(&t);
        if (!strncmp(header + 9, "409 ", 4)) fail("Plus request conflict; check devices in the cabinet");
        if (!strncmp(header + 9, "429 ", 4)) fail("Plus limit reached; check devices in the cabinet");
        fail("Account access denied or unavailable; check login code/account in the "
             "cabinet (or setup auth logout)");
    }

    char *save;
    strtok_r(header, "\r\n", &save);
    uint64_t length = 0;
    int have = 0;
    for (char *line = strtok_r(NULL, "\r\n", &save); line;
         line = strtok_r(NULL, "\r\n", &save)) {
        char *value = strchr(line, ':');
        if (!value) {
            tls_free(&t);
            fail("invalid Plus header");
        }
        *value++ = 0;
        while (*value == ' ' || *value == '\t') {
            value++;
        }
        if (!strcasecmp(line, "X-Plus-Receipt") && strlen(value) == 32 &&
            strspn(value, "0123456789abcdef") == 32) strcpy(receipt, value);
        if (!strcasecmp(line, "Content-Length")) {
            char *end;
            errno = 0;
            length = strtoull(value, &end, 10);
            if (have++ || *value < '0' || *value > '9' || errno || *end ||
                length > limit) {
                tls_free(&t);
                fail("invalid Plus download length");
            }
        } else if (!strcasecmp(line, "Transfer-Encoding") ||
                   (!strcasecmp(line, "Content-Encoding") &&
                    strcasecmp(value, "identity"))) {
            tls_free(&t);
            fail("unsupported Plus response encoding");
        }
    }
    if (!have) {
        tls_free(&t);
        fail("Plus response needs Content-Length");
    }
    fd = open(dest, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0) {
        tls_free(&t);
        fail("cannot create Plus download");
    }

    unsigned char buffer[16384];
    uint64_t total = 0;
    struct download_progress progress;
    progress_start(&progress, length);
    while (total < length) {
        size_t want = length - total;
        if (want > sizeof buffer) {
            want = sizeof buffer;
        }

        int got = tls_read(&t, buffer, want);
        if (got <= 0) {
            close(fd);
            unlink(dest);
            tls_free(&t);
            fail("Plus download truncated");
        }

        size_t off = 0;
        while (off < (size_t)got) {
            ssize_t wrote = write(fd, buffer + off, got - off);
            if (wrote < 0 && errno == EINTR) {
                continue;
            }
            if (wrote <= 0) {
                close(fd);
                unlink(dest);
                tls_free(&t);
                fail("Plus download write failed");
            }
            off += wrote;
        }
        total += got;
        progress_update(&progress, total, 0);
    }
    tls_free(&t);
    if (fsync(fd) || close(fd)) {
        fail("Plus download sync failed");
    }
    if (*receipt) {
        char dir[4096], entry[128], record[4096], digest[65];
        sha_file(dest, digest);
        path(dir, "var/lib/setup/plus-receipts");
        mkdirs(dir);
        snprintf(entry, sizeof entry, "var/lib/setup/plus-receipts/%s", digest);
        path(record, entry);
        write_bytes(record, receipt, 32, 0600);
    }
    progress_update(&progress, total, 1);
}

void private_fetch(const char *url, const char *dest, size_t limit,
                   const char *token_file) {
    account_fetch(url, dest, limit, token_file, NULL, 0);
}

static void configure_plus(const char *token) {
    char dir[4096], credential[4096], config[4096], key[4096];
    path(credential, "etc/setup/auth/plus.token");
    path(config, "etc/setup/repos/plus.json");
    path(dir, "etc/setup/auth");
    mkdirs(dir);
    if (chmod(dir, 0700)) {
        fail("protect Plus credentials");
    }
    write_bytes(credential, token, strlen(token), 0600);
    if (chmod(credential, 0600)) {
        fail("protect Plus credential");
    }
    path(dir, "etc/setup/keys");
    mkdirs(dir);
    path(key, "etc/setup/keys/plus.pub");
    write_bytes(key, PLUS_PUBLIC_KEY, 64, 0644);
    path(dir, "etc/setup/repos");
    mkdirs(dir);
    static const char json[] =
        "{\"id\":\"plus\",\"url\":\"https://synapseos.ru/lk/"
        "repository\",\"key\":\"plus\",\"prefix\":\"\",\"priority\":90,\"official\":"
        "false,\"enabled\":true,\"min_generation\":1,\"token_file\":\"etc/setup/auth/"
        "plus.token\"}";
    write_bytes(config, json, sizeof json - 1, 0600);
}

void plus_command(int argc, char **argv) {
    if (argc != 1 || (strcmp(argv[0], "enable") && strcmp(argv[0], "disable") &&
                      strcmp(argv[0], "status"))) {
        fail("usage: setup plus enable|disable|status");
    }

    char config[4096], credential[4096], dir[4096];
    path(config, "etc/setup/repos/plus.json");
    path(credential, "etc/setup/auth/plus.token");
    if (!strcmp(argv[0], "status")) {
        struct stat st;
        puts(lstat(config, &st) ? "Plus repository is disabled"
                                : "Plus repository is configured; server checks "
                                  "subscription on every access");
        return;
    }
    if (dry_run) {
        fail("plus configuration does not support --dry-run");
    }
    if (geteuid() != 0 && !*root) {
        fail("administrative privileges required");
    }
    path(dir, "var/lib/setup");
    mkdirs(dir);
    char lockpath[4096];
    path(lockpath, "var/lib/setup/lock");
    int lock = open(lockpath, O_WRONLY | O_CREAT | O_NOFOLLOW, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) {
        fail("setup is busy or lock unavailable");
    }
    if (!strcmp(argv[0], "disable")) {
        if (unlink(config) && errno != ENOENT) {
            fail("cannot disable Plus repository");
        }
        save_device(NULL);
        if (unlink(credential) && errno != ENOENT) {
            fail("cannot remove Plus credential");
        }
        close(lock);
        puts("Plus disabled. Installed packages retained.");
        return;
    }

    char token[64];
    if (isatty(STDIN_FILENO)) {
        char *value = getpass("Plus access key: ");
        if (!value || strlen(value) >= sizeof token) {
            fail("invalid Plus key");
        }
        strcpy(token, value);
        memset(value, 0, strlen(value));
    } else {
        if (!fgets(token, sizeof token, stdin)) {
            fail("read Plus key from stdin");
        }
        token[strcspn(token, "\r\n")] = 0;
    }
    if (strlen(token) != 43) {
        fail("invalid Plus key");
    }

    for (int i = 0; token[i]; i++) {
        if (!isalnum((unsigned char)token[i]) && token[i] != '_' && token[i] != '-') {
            fail("invalid Plus key");
        }
    }
    save_device(NULL);
    configure_plus(token);
    memset(token, 0, sizeof token);
    close(lock);
    puts("Plus configured. Run setup update. Subscription is checked by the server.");
}

void auth_command(int argc, char **argv) {
    if (argc > 1 || (argc && strcmp(argv[0], "status") && strcmp(argv[0], "logout"))) {
        fail("usage: setup auth [status|logout]");
    }
    if (dry_run) {
        fail("auth does not support --dry-run");
    }
    if (geteuid() != 0 && !*root) {
        fail("administrative privileges required");
    }

    char dir[4096], lockpath[4096], response[4096], credential[4096], config[4096],
        userpath[4096];
    path(dir, "var/lib/setup");
    mkdirs(dir);
    path(lockpath, "var/lib/setup/lock");
    int lock = open(lockpath, O_WRONLY | O_CREAT | O_NOFOLLOW, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) {
        fail("setup is busy or lock unavailable");
    }
    path(dir, "var/cache/setup");
    mkdirs(dir);
    path(response, "var/cache/setup/auth-response.download");
    path(credential, "etc/setup/auth/plus.token");
    path(config, "etc/setup/repos/plus.json");
    path(userpath, "etc/setup/auth/account");
    struct stat st;
    if (argc && lstat(credential, &st)) {
        if (errno != ENOENT) {
            fail("cannot inspect setup credential");
        }
        puts("Not logged in. Run setup auth.");
        close(lock);
        return;
    }
    unlink(response);
    if (argc && !strcmp(argv[0], "logout")) {
        account_fetch("https://synapseos.ru/lk/auth/logout", response, 4096,
                      "etc/setup/auth/plus.token", NULL, 1);
        unlink(response);
        save_device(NULL);
        if ((unlink(config) && errno != ENOENT) ||
            (unlink(userpath) && errno != ENOENT) ||
            (unlink(credential) && errno != ENOENT)) {
            fail("cannot remove setup account configuration");
        }
        close(lock);
        puts("Logged out. This setup session revoked; installed packages retained.");
        return;
    }
    if (argc) {
        account_fetch("https://synapseos.ru/lk/repository/status.json", response, 4096,
                      "etc/setup/auth/plus.token", NULL, 0);
        size_t len;
        char *data = read_bytes(response, 4096, &len);
        unlink(response);
        struct json *j = parse_json(data, len);
        char username[65];
        int active;
        jstr(j, 0, "username", username, sizeof username);
        if (json_boolean(j, json_get(j, 0, "active"), &active)) {
            fail("invalid account status");
        }
        printf("Account: %s\nPlus: %s\n", username,
               active ? "active" : "inactive; installed packages retained");
        free(j);
        free(data);
        close(lock);
        return;
    }
    puts("Open https://synapseos.ru/lk/login in a browser.\nSign in and choose the "
         "one-time setup login code (valid for 10 minutes).");
    char code[32];
    if (isatty(STDIN_FILENO)) {
        char *value = getpass("One-time login code: ");
        if (!value || strlen(value) >= sizeof code) {
            fail("invalid login code");
        }
        strcpy(code, value);
        memset(value, 0, strlen(value));
    } else {
        if (!fgets(code, sizeof code, stdin)) {
            fail("read one-time login code from stdin");
        }
        code[strcspn(code, "\r\n")] = 0;
    }
    account_fetch("https://synapseos.ru/lk/auth/exchange", response, 4096, NULL, code,
                  1);
    memset(code, 0, sizeof code);
    size_t len;
    char *data = read_bytes(response, 4096, &len);
    unlink(response);
    struct json *j = parse_json(data, len);
    char token[64], username[65];
    jstr(j, 0, "access_token", token, sizeof token);
    jstr(j, 0, "username", username, sizeof username);
    if (strlen(token) != 43) {
        fail("invalid account credential");
    }

    for (int i = 0; token[i]; i++) {
        if (!isalnum((unsigned char)token[i]) && token[i] != '_' && token[i] != '-') {
            fail("invalid account credential");
        }
    }
    int bound = 0;
    if (json_boolean(j, json_get(j, 0, "bound"), &bound) || !bound)
        fail("server did not confirm device registration");
    path(dir, "etc/setup/auth");
    mkdirs(dir);
    if (chmod(dir, 0700)) fail("protect device key directory");
    sha_bytes(token, strlen(token), pending.token_hash);
    save_device(&pending);
    mbedtls_platform_zeroize(&pending, sizeof pending);
    configure_plus(token);
    memset(token, 0, sizeof token);
    write_bytes(userpath, username, strlen(username), 0600);
    memset(data, 0, len);
    free(j);
    free(data);
    close(lock);
    printf("Logged in as %s. Run setup update. Plus availability follows your "
           "subscription.\n",
           username);
}
