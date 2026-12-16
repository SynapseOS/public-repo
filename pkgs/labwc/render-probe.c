// render-probe.c: Измерить выбранный GLX-рендер в пользовательском сеансе
// Автор: Елчинян Арен Артурович, 2026, архитектура x86_64 и aarch64, ABI POSIX
// Подсистема: рабочий стол, первое и последнее изменение: 15.12.2026
// Доступ: общедоступный
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>

#include "render-status.h"

// Прочитать фактический ответ GLX и сообщение загрузчика Mesa
static struct render_status parse_glx(char *data) {
    struct render_status status = {};
    bool accelerated = false, software = false;
    unsigned int vendor = 0;
    char *save = NULL;
    for (char *row = strtok_r(data, "\n", &save); row; row = strtok_r(NULL, "\n", &save)) {
        while (*row == ' ' || *row == '\t') {
            row++;
        }

        static const char prefix[] = "OpenGL renderer string: ";
        if (!strncmp(row, prefix, sizeof(prefix) - 1)) {
            render_copy(status.renderer, sizeof(status.renderer), row + sizeof(prefix) - 1);
        } else if (!strncmp(row, "Vendor: ", 8)) {
            char *hex = strrchr(row, '(');
            if (hex && !strncmp(hex, "(0x", 3)) {
                unsigned long id = strtoul(hex + 3, NULL, 16);
                if (id <= 0xffff) {
                    vendor = (unsigned int)id;
                }
            }
        } else if (!strcmp(row, "Accelerated: yes")) {
            accelerated = true;
        } else if (!strcmp(row, "Accelerated: no")) {
            software = true;
        } else if ((!strncmp(row, "libGL: MESA-LOADER:", 19) ||
                    !strncmp(row, "MESA-LOADER:", 12)) && strstr(row, "dlopen(")) {
            char *end = strstr(row, "_dri.so)");
            if (end) {
                *end = 0;
                char *name = strrchr(row, '/');
                if (name) {
                    render_copy(status.driver, sizeof(status.driver), name + 1);
                }
            }
        }
    }

    status.mode = render_classify(status.renderer[0] != 0, accelerated, vendor, status.driver, status.renderer);
    if (software && status.renderer[0]) {
        status.mode = RENDER_SOFTWARE;
    }
    if (status.mode == RENDER_SOFTWARE && render_contains(status.renderer, "llvmpipe")) {
        render_copy(status.driver, sizeof(status.driver), "Mesa llvmpipe");
    }
    return status;
}

// Прочитать вывод дочернего процесса с ограничением размера
static bool capture_glx(int fd, char *out, size_t capacity) {
    size_t used = 0;
    while (used + 1 < capacity) {
        ssize_t size = read(fd, out + used, capacity - used - 1);
        if (size == 0) {
            out[used] = 0;
            return true;
        }
        if (size < 0 && errno != EINTR) {
            return false;
        }
        if (size > 0) {
            used += (size_t)size;
        }
    }
    return false;
}

// Опубликовать результат отдельного пробного GLX-контекста без смены драйвера
int main(void) {
    struct render_status result = {.mode = RENDER_UNAVAILABLE};
    if (!getenv("DISPLAY") || access("/bin/glibc-graphics", X_OK) || access("/bin/glibc-glxinfo", X_OK)) {
        return render_write("apps", &result) ? 0 : 1;
    }

    int channel[2];
    if (pipe(channel) != 0) {
        return 1;
    }
    pid_t pid = fork();
    if (pid == 0) {
        close(channel[0]);
        if (dup2(channel[1], STDOUT_FILENO) < 0 || dup2(channel[1], STDERR_FILENO) < 0) {
            _exit(126);
        }
        close(channel[1]);
        setenv("LIBGL_DEBUG", "verbose", 1);
        alarm(5);
        execl("/bin/glibc-graphics", "glibc-graphics", "/bin/glibc-glxinfo", "-B", (char *)NULL);
        _exit(127);
    }
    close(channel[1]);

    if (pid > 0) {
        char data[16384];
        bool read_ok = capture_glx(channel[0], data, sizeof(data));
        close(channel[0]);
        if (!read_ok) {
            kill(pid, SIGKILL);
        }
        int status = 0;
        pid_t finished;
        do {
            finished = waitpid(pid, &status, 0);
        } while (finished < 0 && errno == EINTR);

        if (read_ok && finished == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0) {
            result = parse_glx(data);
        }
    } else {
        close(channel[0]);
    }

    return render_write("apps", &result) ? 0 : 1;
}
