/* Read-only temperature collector for the system monitor.  It accepts no paths
 * or commands from the caller because it needs root access to block devices. */
#include <lumine/diskhealth.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static bool whole_disk(const char *name) {
    if (!strncmp(name, "nvme", 4)) {
        const char *p = name + 4;
        if (*p < '0' || *p > '9') return false;
        while (*p >= '0' && *p <= '9') p++;
        if (*p++ != 'n' || *p < '0' || *p > '9') return false;
        while (*p >= '0' && *p <= '9') p++;
        return !*p;
    }
    if (!((name[0] == 's' || name[0] == 'h' || name[0] == 'v') && name[1] == 'd')) return false;
    const char *p = name + 2;
    if (*p < 'a' || *p > 'z') return false;
    while (*p >= 'a' && *p <= 'z') p++;
    return !*p;
}

static void emit(const char *device, const char *sensor, long long milli) {
    if (milli >= -50000 && milli <= 200000)
        printf("%s\t%s\t%lld\n", device, sensor, milli);
}

static void read_name(const char *path, char *out, size_t capacity) {
    FILE *file = fopen(path, "r");
    if (!file) return;
    if (fgets(out, (int)capacity, file)) {
        for (char *p = out; *p; p++)
            if (*p == '\n' || *p == '\r' || *p == '\t') *p = ' ';
        size_t length = strlen(out);
        while (length && out[length - 1] == ' ') out[--length] = 0;
    }
    fclose(file);
}

static unsigned le16(const uint8_t *p) {
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

static void nvme_temperature(const char *name, const struct disk_health *health) {
    const uint8_t *data = health->data;
    unsigned kelvin = le16(data + 1);
    if (kelvin && kelvin != 0xffff)
        emit(name, "NVMe контроллер", (long long)kelvin * 1000 - 273150);
    for (unsigned index = 0; index < 8; index++) {
        kelvin = le16(data + 200 + index * 2);
        if (!kelvin || kelvin == 0xffff) continue;
        char label[32];
        snprintf(label, sizeof(label), "NVMe датчик %u", index + 1);
        emit(name, label, (long long)kelvin * 1000 - 273150);
    }
}

static void ata_temperature(const char *name, const struct disk_health *health) {
    if (!health->data[0] && !health->data[1]) return;
    const uint8_t *found = NULL;
    for (unsigned index = 0; index < 30; index++) {
        const uint8_t *attribute = health->data + 2 + index * 12;
        if (attribute[0] == 194) { found = attribute; break; }
        if (attribute[0] == 190 && !found) found = attribute;
    }
    // ATA SMART raw attributes are vendor-defined; accept only plausible values.
    if (found && found[5] > 0 && found[5] <= 125)
        emit(name, found[0] == 194 ? "ATA SMART 194" : "ATA SMART 190", (long long)found[5] * 1000);
}

static void disks(void) {
    DIR *dir = opendir("/dev");
    if (!dir) return;
    struct dirent *entry;
    unsigned inspected = 0;
    while ((entry = readdir(dir)) != NULL && inspected < 128) {
        if (!whole_disk(entry->d_name)) continue;
        inspected++;
        char path[256];
        if (snprintf(path, sizeof(path), "/dev/%s", entry->d_name) >= (int)sizeof(path)) continue;
        int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) continue;
        struct disk_health health = {0};
        int status = ioctl(fd, DISK_HEALTH_GET, &health);
        close(fd);
        if (status || health.version != DISK_HEALTH_VERSION || !(health.flags & DISK_HEALTH_DATA_VALID)) continue;
        if (health.protocol == DISK_HEALTH_NVME) nvme_temperature(entry->d_name, &health);
        if (health.protocol == DISK_HEALTH_ATA) ata_temperature(entry->d_name, &health);
    }
    closedir(dir);
}

static void acpi(void) {
    FILE *file = fopen("/proc/thermal", "r");
    if (!file) return;
    char header[128];
    if (fgets(header, sizeof(header), file)) {
        char zone[128];
        long long milli;
        int error;
        unsigned count = 0;
        while (count++ < 32 && fscanf(file, "%127s %lld %d", zone, &milli, &error) == 3)
            if (!error) emit("ACPI", zone, milli);
    }
    fclose(file);
}

static void sysfs_class(const char *root, const char *prefix) {
    DIR *dir = opendir(root);
    if (!dir) return;
    struct dirent *entry;
    unsigned devices = 0;
    while ((entry = readdir(dir)) != NULL && devices < 128) {
        if (strncmp(entry->d_name, prefix, strlen(prefix))) continue;
        devices++;
        char folder[256];
        if (snprintf(folder, sizeof(folder), "%s/%s", root, entry->d_name) >= (int)sizeof(folder)) continue;
        char device[128];
        snprintf(device, sizeof(device), "%.*s", (int)sizeof(device) - 1, entry->d_name);
        char description[320];
        snprintf(description, sizeof(description), "%s/%s", folder,
                 !strcmp(prefix, "hwmon") ? "name" : "type");
        char label[80] = {0};
        read_name(description, label, sizeof(label));
        if (*label) snprintf(device, sizeof(device), "%.70s (%.50s)", label, entry->d_name);
        DIR *sensors = opendir(folder);
        if (!sensors) continue;
        struct dirent *sensor;
        unsigned count = 0;
        while ((sensor = readdir(sensors)) != NULL && count < 64) {
            const char *name = sensor->d_name;
            bool thermal = !strcmp(prefix, "thermal_zone") && !strcmp(name, "temp");
            bool hwmon = !strcmp(prefix, "hwmon") && !strncmp(name, "temp", 4) && strstr(name, "_input");
            if (!thermal && !hwmon) continue;
            count++;
            char path[320];
            if (snprintf(path, sizeof(path), "%s/%s", folder, name) >= (int)sizeof(path)) continue;
            FILE *file = fopen(path, "r");
            if (!file) continue;
            long long milli;
            if (fscanf(file, "%lld", &milli) == 1) {
                char sensor_name[80];
                snprintf(sensor_name, sizeof(sensor_name), "%.*s", (int)sizeof(sensor_name) - 1, name);
                if (hwmon) {
                    char label_path[320];
                    snprintf(label_path, sizeof(label_path), "%s/%.*s_label", folder,
                             (int)(strstr(name, "_input") - name), name);
                    read_name(label_path, sensor_name, sizeof(sensor_name));
                    if (!*sensor_name) snprintf(sensor_name, sizeof(sensor_name), "%.*s",
                                                (int)sizeof(sensor_name) - 1, name);
                }
                emit(device, sensor_name, milli);
            }
            fclose(file);
        }
        closedir(sensors);
    }
    closedir(dir);
}

int main(void) {
    acpi();
    sysfs_class("/sys/class/thermal", "thermal_zone");
    sysfs_class("/sys/class/hwmon", "hwmon");
    disks();
    return 0;
}
