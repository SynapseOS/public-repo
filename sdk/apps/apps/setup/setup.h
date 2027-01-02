// setup.h: Общие типы и функции setup
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: Linux (ELF64)
//
// Структуры каталога, плана установки и состояния транзакции
// Подсистема: пакетный менеджер setup
// Первое изменение в истории Git: 11.10.2026
// Последнее изменение: 13.11.2026
// Доступ: общедоступный

#ifndef SYNAPSE_SETUP_H
#define SYNAPSE_SETUP_H
#define _GNU_SOURCE
#include "../qemu-ga/json.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <setjmp.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
struct download_progress {
    long long start, last;
    uint64_t total;
    int tty;
};
void progress_start(struct download_progress *, uint64_t);
void progress_update(struct download_progress *, uint64_t, int);
#if defined(__aarch64__)
#define SETUP_ARCH "aarch64"
#define SETUP_ELF_MACHINE EM_AARCH64
#define ABI "synapse-aarch64-v1"
#else
#define SETUP_ARCH "x86_64"
#define SETUP_ELF_MACHINE EM_X86_64
#define ABI "synapse-x86_64-v1"
#endif
#define MAXPKG 512
#define MAXFILES 4096
#define MAXDEP 32
#define MAXREPO 16
#define MAXMIRROR 4
#define META_LIMIT (4 * 1024 * 1024)
// Only local installed state and transaction snapshots. No upfront allocation.
#ifndef SETUP_STATE_LIMIT
#define SETUP_STATE_LIMIT (16u * 1024 * 1024)
#endif
#if SETUP_STATE_LIMIT < 1 || SETUP_STATE_LIMIT > 64u * 1024 * 1024
#error "SETUP_STATE_LIMIT must be between 1 byte and 64 MiB"
#endif
#define PACKAGE_LIMIT (256 * 1024 * 1024)
struct file {
    char path[512], hash[65], target[512];
    // Прежний путь конфигурации, пусто без переноса
    char migrate[160];
    uint64_t size;
    unsigned mode;
    int config, type;
};
struct package {
    char name[64], version[64], description[256], kind[32], arch[32], abi[64];
    char dep[MAXDEP][192], conflict[MAXDEP][64];
    int ndep, nconf, nfile;
    struct file *files;
    char *manifest;
    size_t manifest_len;
    int repo, explicit, installed, reinstall;
    char hash[65], url[128];
    uint64_t size;
};
struct repo {
    char id[64], url[1024], key[65], prefix[64];
    char mirrors[MAXMIRROR][1024];
    char token_file[512];
    int nmirrors, mirror_checked, priority, official;
    uint64_t minimum, generation;
    time_t expires;
};
extern struct package *available[MAXPKG], *installed[MAXPKG], *chosen[MAXPKG];
extern int navailable, ninstalled, nchosen, nrepo, dry_run, yes;
extern struct repo repos[MAXREPO];
extern jmp_buf failure;
extern int transaction_started;
extern const char *root;
void fail(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
void path(char *out, const char *relative);
void join_path(char *out, size_t cap, const char *parent, const char *leaf);
void mkdirs(const char *p);
void sync_parent(const char *p);
void write_bytes(const char *p, const void *data, size_t len, unsigned mode);
char *read_bytes(const char *p, size_t limit, size_t *len);
void copy_file(const char *src, const char *dest, unsigned mode, int exclusive);
void copy_file_unsynced(const char *src, const char *dest, unsigned mode, int exclusive);
void sha_file(const char *p, char out[65]);
void sha_bytes(const void *p, size_t n, char out[65]);
int unhex(const char *s, unsigned char *out, size_t len);
int safe_path(const char *s);
struct stat;
int sudo_path(const char *path);
int sudo_metadata(const struct file *file, const struct stat *st);
int valid_name(const char *s);
struct json *parse_json(const char *s, size_t len);
void object_fields(struct json *j, int t, const char *allowed);
void jstr(struct json *j, int t, const char *key, char *out, size_t cap);
uint64_t jnum(struct json *j, int t, const char *key);
enum package_origin { PackageArchive, PackageInstalled, PackageSummary };
struct package *parse_manifest(struct json *j, int t, enum package_origin origin);
struct package *parse_package(struct json *j, int t);
void load_state(void);
void load_public_catalog(void);
void invalidate_public_catalog(void);
void publish_public_catalog(struct package **state, int count);
void load_repos(int update);
void plus_command(int argc, char **argv);
int analytics_command(int argc, char **argv);
void analytics_completed(void);
void auth_command(int argc, char **argv);
void private_fetch(const char *url, const char *dest, size_t limit,
                   const char *token_file);
void fetch(const char *url, const char *dest, size_t limit);
void fetch_package(struct repo *r, const char *relative, const char *dest,
                   size_t limit, const char *hash);
int version_cmp(const char *a, const char *b);
int satisfies(const char *version, const char *constraint);
void solve(int argc, char **argv, int upgrade);
void plan_remove(int argc, char **argv);
int kernel_boot_has_space(const struct package *p);
void clean_kernels(void);
void kernel_clean_hint(void);
void transact(void);
void recover(void);
void verify(int argc, char **argv);
void serialize_db(const char *dest);
void extract(struct package *p, const char *archive, const char *stage);
int package_same(struct package *a, struct package *b);
#endif
