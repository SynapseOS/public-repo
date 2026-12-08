// Local i915 desktop only. The normal launcher selects this supervisor after probe.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PREFIX "/opt/synapse/intel-iris"
#define COMPOSITOR "/usr/libexec/labwc/labwc"
#define CLEAN_ENV PREFIX "/lib/labwc-environment.so"
#define PRIVATE_LIBS PREFIX "/lib:/usr/lib/labwc/runtime:/usr/lib/weston/runtime:/usr/lib"

static volatile sig_atomic_t interrupted;
static volatile sig_atomic_t active;

static void stop_session(int sig) {
    interrupted = sig;
    if (active > 0) kill(-(pid_t)active, sig);
}

static long long monotonic_ms(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) < 0) return -1;
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// Only kill children created here. Task-group isolation includes the probe's children.
static bool gate_path(char path[512], pid_t pid) {
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    char id[38];
    FILE *f = fopen("/proc/sys/kernel/random/boot_id", "r");
    if (!f) return false;
    bool valid = fgets(id, sizeof(id), f) && strspn(id, "0123456789abcdef-") == 36 && id[36] == '\n';
    fclose(f);
    if (!runtime || !valid) return false;
    id[36] = 0;
    return snprintf(path, 512, "%s/.iris-starting.%s.%ld", runtime, id, (long)pid) < 512;
}

static pid_t start(bool probe) {
    pid_t child = fork();
    if (child == 0) {
        signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL); signal(SIGHUP, SIG_DFL);
        if (setpgid(0, 0)) _exit(126);
        if (probe) {
            if (dup2(STDERR_FILENO, STDOUT_FILENO) < 0) _exit(126);
            execl(PREFIX "/bin/verify-session", "verify-session", (char *)NULL);
        } else {
            char gate[512];
            if (!gate_path(gate, getpid())) _exit(126);
            int fd = open(gate, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
            if (fd < 0 || close(fd)) _exit(126);
            if (setenv("LD_LIBRARY_PATH", PRIVATE_LIBS, 1) || setenv("LD_PRELOAD", CLEAN_ENV, 1)) _exit(126);
            execl(COMPOSITOR, COMPOSITOR, "--verbose", (char *)NULL);
        }
        perror("labwc: exec child");
        _exit(127);
    }
    if (child > 0) {
        // The child also sets its own group before exec. Cover signals during fork.
        setpgid(child, child);
        active = child;
        if (interrupted) kill(-child, interrupted);
    }
    return child;
}

static int child_status(pid_t child, int *status, int flags) {
    int rc;
    do rc = waitpid(child, status, flags); while (rc < 0 && errno == EINTR);
    if (rc == child) active = 0;
    return rc;
}

static void terminate_and_wait(pid_t child, bool reaped) {
    // No new seat owner until the old compositor has exited and closed its fds.
    kill(-child, SIGTERM);
    if (!reaped) {
        int status;
        for (int n = 0; n < 15; n++) {
            if (child_status(child, &status, WNOHANG) != 0) { reaped = true; break; }
            usleep(100000);
        }
    }
    kill(-child, SIGKILL);
    if (!reaped) { int status; child_status(child, &status, 0); }
}

static bool probe_ok(void) {
    long long started = monotonic_ms();
    if (started < 0) return false;
    pid_t child = start(true);
    if (child < 0) return false;
    int status;
    long long now;
    while (!interrupted && (now = monotonic_ms()) >= 0 && now - started < 90000) {
        int rc = child_status(child, &status, WNOHANG);
        if (rc == child) {
            if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return true;
            terminate_and_wait(child, true);
            return false;
        }
        if (rc < 0) break;
        usleep(200000);
    }
    fputs("labwc: Intel verification interrupted or timed out\n", stderr);
    terminate_and_wait(child, false);
    return false;
}

// This i915 message follows the actual damage copy to the current eDP framebuffer.
// It is emitted once per boot; a prior PID cannot certify a new desktop.
static long scanout_owner(void) {
    FILE *file = fopen("/dev/dmesg", "r");
    if (!file) return -1;
    long owner = 0;
    char line[512];
    while (fgets(line, sizeof(line), file)) {
        long pid;
        unsigned long rects;
        int end = 0;
        if (sscanf(line, "i915: Labwc pid=%ld wrote %lu damage rectangles to eDP scanout%n",
                &pid, &rects, &end) == 2 && end > 0 && pid > 0 && rects > 0) { owner = pid; break; }
    }
    if (ferror(file)) owner = -1;
    fclose(file);
    return owner;
}

static int fallback(void) {
    if (interrupted) return 128 + interrupted;
    fprintf(stderr, "labwc: starting standard Pixman session\n");
    if (setenv("WLR_RENDERER", "pixman", 1)) return 126;
    execl(COMPOSITOR, COMPOSITOR, "--verbose", (char *)NULL);
    perror("labwc: exec Pixman");
    return 127;
}

static int supervise(FILE *logfile) {
    long long started = monotonic_ms();
    if (started < 0) return fallback();
    pid_t child = start(false);
    if (child < 0) return fallback();
    char gate[512];
    bool have_gate = gate_path(gate, child);
    bool intel = false, confirmed = false, reaped = false;
    long long first_frame = -1, now;
    int status;
    while (!interrupted && (now = monotonic_ms()) >= 0 && now - started < 45000) {
        int rc = child_status(child, &status, WNOHANG);
        if (rc != 0) { reaped = rc == child; break; }
        char line[1024];
        clearerr(logfile);
        while (fgets(line, sizeof(line), logfile)) {
            const char *renderer = strstr(line, "[render/gles2/renderer.c:");
            if (renderer && strstr(renderer, "GL renderer: Mesa Intel(R)") && strstr(renderer, "(ADL GT2)")) intel = true;
            if (strstr(line, "Creating pixman renderer")) goto rejected;
        }
        if (intel && first_frame < 0 && scanout_owner() == child) first_frame = now;
        if (first_frame >= 0 && now - first_frame >= 3000) { confirmed = true; break; }
        usleep(250000);
    }
rejected:
    if (confirmed && (!have_gate || unlink(gate))) confirmed = false;
    if (!confirmed) {
        fprintf(stderr, "labwc: native Iris session pid=%ld did not pass startup (Intel=%d eDP=%d)\n",
            (long)child, intel, first_frame >= 0);
        terminate_and_wait(child, reaped);
        // Leave the rejected PID marker until this runtime is cleared. A delayed
        // autostart hook must not claim the ticket between exit and fallback.
        return fallback();
    }
    fprintf(stderr, "labwc: native Iris pid=%ld Intel GLES and physical eDP damage confirmed\n", (long)child);
    fclose(logfile);
    if (child_status(child, &status, 0) != child) return 1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

int main(void) {
    signal(SIGTERM, stop_session); signal(SIGINT, stop_session); signal(SIGHUP, stop_session);
    const char *path = getenv("SYNAPSE_I915_DESKTOP_LOG");
    if (!path || access(CLEAN_ENV, R_OK) || scanout_owner() != 0 || !probe_ok()) return fallback();
    // Do not consume any renderer lines left by an old or isolated session.
    FILE *logfile = fopen(path, "r");
    if (!logfile || fseeko(logfile, 0, SEEK_END)) return fallback();
    return supervise(logfile);
}
