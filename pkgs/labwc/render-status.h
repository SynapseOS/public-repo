// render-status.h: Состояние рендера сеанса Labwc и проверки OpenGL
// Автор: Елчинян Арен Артурович, 2026, архитектура x86_64 и aarch64, ABI POSIX
// Подсистема: рабочий стол, первое изменение: 15.12.2026, последнее: 16.12.2026
// Доступ: общедоступный
#ifndef SYNAPSE_RENDER_STATUS_H
#define SYNAPSE_RENDER_STATUS_H

#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

enum render_mode {
    RENDER_UNKNOWN,
    RENDER_UNAVAILABLE,
    RENDER_SOFTWARE,
    RENDER_INTEL,
    RENDER_AMD,
    RENDER_NVIDIA,
    RENDER_OTHER,
};

struct render_status {
    enum render_mode mode;
    char driver[64];
    char renderer[160];
};

// Искать имена драйверов без зависимости от регистра и локали процесса
static inline bool render_contains(const char *text, const char *part) {
    for (; *text; text++) {
        if (strncasecmp(text, part, strlen(part)) == 0) {
            return true;
        }
    }
    return false;
}

// Считать PCI vendor только от подтверждённого активного рендера
static inline enum render_mode render_classify(bool available, bool accelerated, unsigned int vendor,
        const char *driver, const char *renderer) {
    if (!available) {
        return RENDER_UNAVAILABLE;
    }
    if (render_contains(renderer, "pixman") || render_contains(renderer, "llvmpipe") ||
        render_contains(renderer, "softpipe") || render_contains(renderer, "swrast") ||
        render_contains(renderer, "lavapipe") || render_contains(renderer, "swiftshader") ||
        render_contains(driver, "swrast") || !strcasecmp(driver, "pixman")) {
        return RENDER_SOFTWARE;
    }
    if (!accelerated) {
        return RENDER_UNKNOWN;
    }
    switch (vendor) {
    case 0x8086: return RENDER_INTEL;
    case 0x1002: return RENDER_AMD;
    case 0x10de: return RENDER_NVIDIA;
    default: return RENDER_OTHER;
    }
}

// Отделить неизвестный результат от ошибки создания контекста
static inline const char *render_label(enum render_mode mode) {
    switch (mode) {
    case RENDER_INTEL: return "Intel";
    case RENDER_AMD: return "AMD";
    case RENDER_NVIDIA: return "NVIDIA";
    case RENDER_SOFTWARE: return "программный";
    case RENDER_UNAVAILABLE: return "недоступен";
    case RENDER_OTHER: return "аппаратный";
    default: return "неизвестно";
    }
}

// Ограничить формат строками без управляющих символов
static inline void render_copy(char *out, size_t capacity, const char *text) {
    if (!text) {
        text = "";
    }
    size_t i = 0;
    for (; text[i] && i + 1 < capacity; i++) {
        unsigned char c = (unsigned char)text[i];
        out[i] = c < 32 || c > 126 ? ' ' : (char)c;
    }
    out[i] = 0;
}

// Использовать отдельный путь для каждого сокета Wayland
static inline bool render_path(char *out, size_t capacity, const char *kind) {
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    const char *display = getenv("WAYLAND_DISPLAY");
    if (!runtime || runtime[0] != '/' || !display || !*display ||
        strspn(display, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != strlen(display)) {
        return false;
    }
    int length = snprintf(out, capacity, "%s/synapse-render-%s-%s", runtime, display, kind);
    return length > 0 && (size_t)length < capacity;
}

// Опубликовать полный снимок атомарно в каталоге сеанса пользователя
static inline bool render_write(const char *kind, const struct render_status *status) {
    char path[512], temp[528];
    if (!render_path(path, sizeof(path), kind)) {
        return false;
    }
    snprintf(temp, sizeof(temp), "%s.XXXXXX", path);
    int fd = mkstemp(temp);
    if (fd < 0) {
        return false;
    }
    char data[256];
    int length = snprintf(data, sizeof(data), "%d\n%s\n%s\n",
        (int)status->mode, status->driver, status->renderer);
    bool ok = length > 0 && (size_t)length < sizeof(data) && write(fd, data, (size_t)length) == length;
    if (close(fd) != 0) {
        ok = false;
    }

    if (ok && rename(temp, path) == 0) {
        return true;
    }
    unlink(temp);
    return false;
}

// Прочитать снимок текущего сеанса и не открыть подставленный FIFO или ссылку
static inline struct render_status render_read(const char *kind) {
    char path[512], data[256];
    struct render_status result = {};
    if (!render_path(path, sizeof(path), kind)) {
        return result;
    }
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        return result;
    }

    struct stat attr;
    ssize_t length = fstat(fd, &attr) == 0 && S_ISREG(attr.st_mode) && attr.st_uid == getuid()
        ? read(fd, data, sizeof(data) - 1) : -1;
    close(fd);
    if (length <= 0 || data[length - 1] != '\n') {
        return result;
    }

    data[length - 1] = 0;
    char *driver = strchr(data, '\n');
    if (!driver || driver != data + 1 || data[0] < '0' || data[0] > '0' + RENDER_OTHER) {
        return result;
    }
    *driver++ = 0;
    char *renderer = strchr(driver, '\n');
    if (!renderer) {
        return result;
    }
    *renderer++ = 0;
    result.mode = (enum render_mode)(data[0] - '0');
    render_copy(result.driver, sizeof(result.driver), driver);
    render_copy(result.renderer, sizeof(result.renderer), renderer);
    return result;
}

// Только явный выбор Pixman запрещает пробовать GPU при входе
static inline bool render_pixman_path(char *out, size_t capacity) {
    const char *home = getenv("HOME");
    if (!home || home[0] != '/') {
        return false;
    }

    int length = snprintf(out, capacity, "%s/.config/synapse/desktop-pixman", home);
    return length > 0 && (size_t)length < capacity;
}

// Сохранить выбор пользователя независимо от аппаратных настроек
static inline bool render_icon_path(char *out, size_t capacity) {
    const char *home = getenv("HOME");
    if (!home || home[0] != '/') {
        return false;
    }
    int length = snprintf(out, capacity, "%s/.config/synapse/hide-render-icon", home);
    return length > 0 && (size_t)length < capacity;
}

// Сформировать одинаковую строку для панели и настроек
static inline void render_description(char *out, size_t capacity, const char *label,
        const struct render_status *status) {
    snprintf(out, capacity, "%s (%s)\nДрайвер: %s, renderer: %s", label, render_label(status->mode),
        status->driver[0] ? status->driver : "не определён",
        status->renderer[0] ? status->renderer : "неизвестен");
}

#endif
