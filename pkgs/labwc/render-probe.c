// render-probe.c: Измерить выбранный GLX-рендер в пользовательском сеансе
// Автор: Елчинян Арен Артурович, 2026, архитектура x86_64 и aarch64, ABI POSIX
// Подсистема: рабочий стол, первое изменение: 15.12.2026, последнее: 17.12.2026
// Доступ: общедоступный
#include <errno.h>
#include <signal.h>
#include <time.h>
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
    if (!status.driver[0] && status.mode == RENDER_INTEL && render_contains(status.renderer, "Iris")) {
        render_copy(status.driver, sizeof(status.driver), "Mesa Iris");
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

// Проверить GLX в отдельном процессе с ограничением времени
static bool probe_glx(struct render_status *result, const char *tool) {
    int channel[2];
    if (pipe(channel) != 0) {
        perror("GLX pipe");
        return false;
    }
    pid_t pid = fork();
    if (pid == 0) {
        close(channel[0]);
        if (dup2(channel[1], STDOUT_FILENO) < 0 || dup2(channel[1], STDERR_FILENO) < 0) {
            _exit(126);
        }
        close(channel[1]);
        setenv("LIBGL_DEBUG", "verbose", 1);
        signal(SIGALRM, SIG_DFL);
        // Ограничение относится только к дочерней проверке. Долгий запуск игр имеет отдельный бюджет.
        sigset_t unblock;
        sigemptyset(&unblock);
        sigaddset(&unblock, SIGALRM);
        if (sigprocmask(SIG_UNBLOCK, &unblock, NULL) != 0) {
            _exit(126);
        }
        alarm(3);
        execl("/bin/glibc-graphics", "glibc-graphics", tool, "-B", (char *)NULL);
        _exit(127);
    }
    close(channel[1]);

    if (pid > 0) {
        char data[32768] = {0};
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
            *result = parse_glx(data);
            if (result->mode != RENDER_UNAVAILABLE) {
                return true;
            }
        }

        struct timespec ended = {0};
        clock_gettime(CLOCK_MONOTONIC, &ended);
        fprintf(stderr, "GLX failed read=%d wait=%d exit=%d signal=%d pid=%ld end_ms=%lld bytes=%zu\n",
            read_ok, finished == pid, WIFEXITED(status) ? WEXITSTATUS(status) : -1,
            WIFSIGNALED(status) ? WTERMSIG(status) : 0, (long)pid,
            (long long)ended.tv_sec * 1000 + ended.tv_nsec / 1000000, strlen(data));
        if (read_ok) {
            fprintf(stderr, "GLX output: %.512s\n", data);
        }
    } else {
        perror("GLX fork");
        close(channel[0]);
    }

    return false;
}

// Одна неудачная попытка под нагрузкой ещё не определяет состояние GLX
int main(void) {
    struct render_status result = {.mode = RENDER_UNAVAILABLE};
    const char *display = getenv("DISPLAY");
    const char *tool = "/usr/libexec/labwc/glx-renderer";
    if (access(tool, X_OK) != 0 && errno == ENOENT) tool = "/bin/glibc-glxinfo";
    struct timespec start = {0}, end = {0};
    clock_gettime(CLOCK_MONOTONIC, &start);

    if (!display || !*display || access("/bin/glibc-graphics", X_OK) || access(tool, X_OK)) {
        fprintf(stderr, "GLX missing DISPLAY or executable\n");
    } else {
        for (int attempt = 1; attempt <= 2; attempt++) {
            bool ok = probe_glx(&result, tool);
            clock_gettime(CLOCK_MONOTONIC, &end);
            long ms = (end.tv_sec - start.tv_sec) * 1000 + (end.tv_nsec - start.tv_nsec) / 1000000;
            fprintf(stderr, "GLX attempt=%d elapsed_ms=%ld mode=%d driver=%s renderer=%s\n",
                attempt, ms, result.mode, result.driver, result.renderer);

            // Повторяем только быстрый отказ, например при старте Xwayland.
            if (ok || ms >= 2900) {
                break;
            }

            if (attempt == 1) {
                sleep(1);
            }
        }
    }

    if (result.mode == RENDER_UNAVAILABLE) {
        result = (struct render_status){.mode = RENDER_UNAVAILABLE};
    }

    if (!render_write("apps", &result)) {
        fprintf(stderr, "GLX status publication failed errno=%d\n", errno);
        return 1;
    }

    return result.mode == RENDER_UNAVAILABLE ? 1 : 0;
}
