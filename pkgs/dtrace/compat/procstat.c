// procstat.c: Чтение карты процесса и auxiliary vector из procfs
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: userspace C
// Подсистема: совместимость DTrace
// Первое и последнее изменение: 10.12.2026
// Доступ: общедоступный
#include <libprocstat.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct procstat *procstat_open_sysctl(void) {
    return calloc(1, sizeof(struct procstat));
}

void procstat_close(struct procstat *ps) {
    free(ps);
}

struct kinfo_proc *procstat_getprocs(struct procstat *ps, int what, pid_t pid, int *count) {
    struct kinfo_proc *kp;
    char path[64];

    if (ps == NULL || count == NULL || what != KERN_PROC_PID || pid <= 0) {
        errno = EINVAL;
        return NULL;
    }

    snprintf(path, sizeof(path), "/proc/%d", pid);

    if (access(path, F_OK) != 0) {
        return NULL;
    }

    kp = calloc(1, sizeof(*kp));

    if (kp == NULL) {
        return NULL;
    }

    kp->ki_pid = pid;
    ps->pid = pid;
    *count = 1;
    return kp;
}

void procstat_freeprocs(struct procstat *ps, struct kinfo_proc *kp) {
    (void)ps;
    free(kp);
}

int procstat_getpathname(struct procstat *ps, struct kinfo_proc *kp, char *path, size_t size) {
    char procpath[64];
    ssize_t length;

    if (ps == NULL || kp == NULL || path == NULL || size == 0) {
        return EINVAL;
    }

    snprintf(procpath, sizeof(procpath), "/proc/%d/exe", kp->ki_pid);
    length = readlink(procpath, path, size - 1);

    if (length < 0) {
        return errno;
    }

    if ((size_t)length == size - 1) {
        path[0] = '\0';
        return ENAMETOOLONG;
    }

    path[length] = '\0';
    return 0;
}

struct kinfo_vmentry *procstat_getvmmap(struct procstat *ps, struct kinfo_proc *kp, int *count) {
    struct kinfo_vmentry *entries;
    FILE *file;
    char path[64];
    char *line;
    size_t line_size;
    int used;
    int allocated;

    if (ps == NULL || kp == NULL || count == NULL) {
        errno = EINVAL;
        return NULL;
    }

    snprintf(path, sizeof(path), "/proc/%d/maps", kp->ki_pid);
    file = fopen(path, "r");

    if (file == NULL) {
        return NULL;
    }

    entries = NULL;
    line = NULL;
    line_size = 0;
    used = 0;
    allocated = 0;

    while (getline(&line, &line_size, file) >= 0) {
        struct kinfo_vmentry *entry;
        unsigned long start;
        unsigned long end;
        unsigned long offset;
        unsigned long inode;
        char permissions[5];
        int path_offset;
        int fields;
        size_t length;

        if (used == allocated) {
            struct kinfo_vmentry *grown;
            int new_size;

            new_size = allocated == 0 ? 16 : allocated * 2;
            grown = realloc(entries, (size_t)new_size * sizeof(*entries));

            if (grown == NULL) {
                free(entries);
                free(line);
                fclose(file);
                return NULL;
            }

            entries = grown;
            allocated = new_size;
        }

        entry = &entries[used];
        memset(entry, 0, sizeof(*entry));
        path_offset = 0;
        fields = sscanf(line, "%lx-%lx %4s %lx %*s %lu %n", &start, &end, permissions,
            &offset, &inode, &path_offset);

        if (fields != 5) {
            continue;
        }

        entry->kve_start = start;
        entry->kve_end = end;
        entry->kve_offset = offset;
        entry->kve_vn_fileid = inode;
        entry->kve_type = path_offset > 0 && line[path_offset] != '\n' ? KVME_TYPE_VNODE : 0;
        entry->kve_protection = (permissions[0] == 'r' ? KVME_PROT_READ : 0) |
            (permissions[1] == 'w' ? KVME_PROT_WRITE : 0) |
            (permissions[2] == 'x' ? KVME_PROT_EXEC : 0);

        if (entry->kve_type == KVME_TYPE_VNODE) {
            length = strlen(line + path_offset);

            if (length > 0 && line[path_offset + length - 1] == '\n') {
                length--;
            }

            if (length >= sizeof(entry->kve_path)) {
                length = sizeof(entry->kve_path) - 1;
            }

            memcpy(entry->kve_path, line + path_offset, length);
            entry->kve_path[length] = '\0';
        }

        used++;
    }

    free(line);
    fclose(file);
    *count = used;
    return entries;
}

void procstat_freevmmap(struct procstat *ps, struct kinfo_vmentry *kve) {
    (void)ps;
    free(kve);
}

Elf_Auxinfo *procstat_getauxv(struct procstat *ps, struct kinfo_proc *kp, int *count) {
    Elf_Auxinfo *auxv;
    FILE *file;
    char path[64];
    size_t bytes;

    if (ps == NULL || kp == NULL || count == NULL) {
        errno = EINVAL;
        return NULL;
    }

    snprintf(path, sizeof(path), "/proc/%d/auxv", kp->ki_pid);
    file = fopen(path, "r");

    if (file == NULL) {
        return NULL;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }

    long length = ftell(file);

    if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }

    bytes = (size_t)length;
    auxv = malloc(bytes == 0 ? 1 : bytes);

    if (auxv == NULL) {
        fclose(file);
        return NULL;
    }

    if (bytes > 0 && fread(auxv, 1, bytes, file) != bytes) {
        free(auxv);
        fclose(file);
        return NULL;
    }

    fclose(file);
    *count = (int)(bytes / sizeof(*auxv));
    return auxv;
}

void procstat_freeauxv(struct procstat *ps, Elf_Auxinfo *auxv) {
    (void)ps;
    free(auxv);
}
