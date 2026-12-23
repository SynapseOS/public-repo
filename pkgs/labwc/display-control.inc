// Управление единственным линейным экраном текущего сеанса. Размер буфера
// устройства неизменен. Частота панели меняется только через владельца fb0.
#include "panel-abi.h"
#include <sys/stat.h>
#include <pixman.h>

struct desk_mode { unsigned w, h, hz, fps; };
static struct {
    struct desk_mode active, previous, next;
    unsigned token, phase, actual, maximum;
    uint64_t deadline;
    int error;
    bool hardware, restoring, status_pending;
    char path[384], config[512];
} desk;

static bool desk_valid(struct desk_mode m) {
    return m.w >= 640 && m.h >= 480 && m.w <= synapse_fb_width && m.h <= synapse_fb_height &&
        (m.hz == 0 || (desk.maximum && (m.hz == 60 || m.hz == desk.maximum))) &&
        (m.fps == 0 || m.fps == 1000 || (m.fps >= 24 && m.fps <= 240));
}

static bool desk_write(const char *file, const char *line) {
    char tmp[560];
    snprintf(tmp, sizeof tmp, "%s.XXXXXX", file);
    int fd = mkstemp(tmp);
    if (fd < 0) return false;
    size_t len = strlen(line);
    ssize_t written = write(fd, line, len);
    int error = written < 0 ? errno : (size_t)written != len ? EIO : 0;
    if (close(fd) && !error) error = errno;
    if (!error && rename(tmp, file)) error = errno;
    if (error) {
        unlink(tmp);
        errno = error;
        return false;
    }
    return true;
}

static void desk_status(void) {
    char file[448], line[256];
    snprintf(file, sizeof file, "%s/status", desk.path);
    snprintf(line, sizeof line, "%u %u %d %u %u %u %u %u %u %u %u\n",
        desk.token, desk.phase, desk.error, synapse_fb_width, synapse_fb_height,
        desk.active.w, desk.active.h, desk.actual, desk.maximum, desk.active.hz, desk.active.fps);
    if (!desk_write(file, line)) {
        if (!desk.status_pending)
            wlr_log_errno(WLR_ERROR, "SYNAPSE_DISPLAY cannot publish status");
        desk.status_pending = true;
        return;
    }
    desk.status_pending = false;
    wlr_log(WLR_INFO, "SYNAPSE_DISPLAY status id=%u phase=%u error=%d panel=%ux%u logical=%ux%u hz=%u max=%u fps=%u",
        desk.token, desk.phase, desk.error, synapse_fb_width, synapse_fb_height,
        desk.active.w, desk.active.h, desk.actual, desk.maximum, desk.active.fps);
}

static int desk_panel(unsigned action, unsigned hz, struct syn_panel_v1 *p) {
    *p = (struct syn_panel_v1){.version=1, .action=action, .hz=hz};
    if (ioctl(synapse_fb_fd, SYN_PANEL_V1, p)) return -errno;
    desk.actual = p->current_hz;
    desk.maximum = p->maximum_hz;
    return 0;
}

static bool desk_commit(struct wlr_output *out, struct desk_mode m) {
    struct wlr_output_state state;
    wlr_output_state_init(&state);
    wlr_output_state_set_custom_mode(&state, m.w, m.h, (desk.actual ? desk.actual : 60) * 1000);
    bool ok = wlr_output_commit_state(out, &state);
    wlr_output_state_finish(&state);
    if (ok) {
        desk.active = m;
        unsigned limit = m.fps ? m.fps : (desk.actual ? desk.actual : 60);
        fb_period_ns = 1000000000ULL / limit;
        fb_deadline_ns = 0;
        synapse_fb_force_full = true;
        wlr_output_schedule_frame(out);
    }
    return ok;
}

static void desk_cancel(struct wlr_output *out, int err) {
    struct syn_panel_v1 p;
    if (desk.hardware) {
        int rc = desk_panel(3, 0, &p);
        if (rc && rc != -EAGAIN) err = rc;
        desk.actual = 0;
    }
    desk.error = desk_commit(out, desk.previous) ? err : -EIO;
    desk.phase = 0;
    desk.hardware = desk.restoring = false;
    desk_status();
}

static void desk_keep(struct wlr_output *out) {
    struct syn_panel_v1 p;
    if (desk.hardware && desk_panel(2, 0, &p)) {
        desk_cancel(out, -ETIMEDOUT);
        return;
    }
    if (!desk.restoring) {
        char line[128];
        snprintf(line, sizeof line, "%u %u %u %u\n", desk.active.w, desk.active.h,
            desk.active.hz, desk.active.fps);
        if (!desk.config[0] || !desk_write(desk.config, line)) desk.error = -EIO;
    }
    desk.phase = 0;
    desk.hardware = desk.restoring = false;
    desk_status();
}

static void desk_preview(struct wlr_output *out) {
    if (!desk_commit(out, desk.next)) {
        desk_cancel(out, -EIO);
        return;
    }
    desk.phase = 2;
    desk.deadline = fb_now_ns() + 15000000000ULL;
    if (desk.restoring) desk_keep(out);
    else desk_status();
}

static void desk_begin(struct wlr_output *out, struct desk_mode m) {
    desk.error = 0;
    desk.previous = desk.active;
    desk.next = m;
    if (!desk_valid(m)) {
        desk.error = -EINVAL;
        desk.restoring = false;
        desk_status();
        return;
    }
    unsigned target = m.hz ? m.hz : desk.maximum;
    if (target && target != desk.actual) {
        struct syn_panel_v1 p;
        int rc = desk_panel(1, target, &p);
        if (rc) {
            desk.error = rc;
            desk.restoring = false;
        } else {
            desk.phase = 1;
            desk.hardware = true;
            desk.deadline = fb_now_ns() + 5000000000ULL;
        }
        desk_status();
    } else desk_preview(out);
}

static FILE *desk_open(const char *file) {
    int fd = open(file, O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd < 0) return NULL;
    struct stat st;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() && st.st_size <= 128) {
        FILE *f = fdopen(fd, "r");
        if (f) return f;
    }
    close(fd);
    return NULL;
}

static void desk_poll(struct wlr_output *out) {
    if (!out->enabled) return;
    struct syn_panel_v1 p;
    unsigned old = desk.actual, max = desk.maximum;
    int query = desk_panel(0, 0, &p);
    bool queried = query == 0;
    if (!desk.path[0]) {
        static bool warned;
        const char *dir = getenv("XDG_RUNTIME_DIR"), *home = getenv("HOME");
        if (!dir || dir[0] != '/' || strlen(dir) > 350) {
            if (!warned) wlr_log(WLR_ERROR, "SYNAPSE_DISPLAY invalid XDG_RUNTIME_DIR");
            warned = true;
            return;
        }
        snprintf(desk.path, sizeof desk.path, "%s/syn-display", dir);
        struct stat st;
        int error = 0;
        if ((mkdir(desk.path, 0700) && errno != EEXIST) || lstat(desk.path, &st))
            error = errno;
        else if (!S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 0777) != 0700)
            error = EACCES;
        if (error) {
            if (!warned) wlr_log(WLR_ERROR, "SYNAPSE_DISPLAY runtime directory unavailable errno=%d", error);
            warned = true;
            desk.path[0] = 0;
            return;
        }
        warned = false;
        wlr_log(WLR_INFO, "SYNAPSE_DISPLAY logical modes ready panel_query=%d", query);
        char stale[448];
        snprintf(stale, sizeof stale, "%s/request", desk.path);
        unlink(stale);
        desk.active = (struct desk_mode){synapse_fb_width, synapse_fb_height, desk.actual, 0};
        if (!desk.maximum) desk.active.hz = 0;
        if (home && home[0]=='/' && strlen(home)<460) {
            snprintf(desk.config, sizeof desk.config, "%s/.synapse-display-v1", home);
        }
        desk_status();
        old = 0;
        max = 0;
    } else if (desk.status_pending) {
        desk_status();
    }
    if (desk.phase && fb_now_ns() >= desk.deadline) {
        desk_cancel(out, -ETIMEDOUT);
    } else if (desk.phase == 1) {
        if (!queried || !p.state) desk_cancel(out, p.error ? p.error : -EIO);
        else if (p.state == 2) desk_preview(out);
    } else if (desk.phase == 2 && desk.hardware && (!queried || p.state != 2)) {
        desk_cancel(out, -EIO);
    } else if (!desk.phase && (old != desk.actual || max != desk.maximum)) {
        if (desk.actual && !p.state) {
            if (desk.token <= 1 && desk.maximum) desk.active.hz = desk.actual;
            if (!desk_commit(out, desk.active)) desk.error = -EIO;
        }
        desk_status();
    }
    if (!desk.phase && (!desk.token || (desk.token == 1 && !max && desk.maximum))) {
        desk.token = 1;
        FILE *cfg = desk_open(desk.config);
        if (cfg) {
            struct desk_mode m;
            if (fscanf(cfg, "%u %u %u %u", &m.w, &m.h, &m.hz, &m.fps) == 4) {
                if (!desk.maximum) m.hz = 0;
                if (!desk_valid(m)) { fclose(cfg); return; }
                desk.restoring = true;
                desk_begin(out, m);
            }
            fclose(cfg);
        }
    }
    char path[448];
    snprintf(path, sizeof path, "%s/request", desk.path);
    FILE *f = desk_open(path);
    if (!f) return;
    unlink(path);
    unsigned id, action;
    struct desk_mode m;
    int n = fscanf(f, "%u %u %u %u %u %u", &id, &action, &m.w, &m.h, &m.hz, &m.fps);
    fclose(f);
    if (n < 2 || id < 2) {
        wlr_log(WLR_ERROR, "SYNAPSE_DISPLAY malformed request");
        return;
    }
    wlr_log(WLR_INFO, "SYNAPSE_DISPLAY request id=%u action=%u current=%u phase=%u", id, action, desk.token, desk.phase);
    if (!desk.phase && action == 1 && n == 6) {
        desk.token = id;
        desk_begin(out, m);
    } else if (desk.phase && id == desk.token) {
        if (action == 2 && desk.phase == 2) desk_keep(out);
        else if (action == 3) desk_cancel(out, 0);
    }
}

static int desk_timer(void *data) {
    desk_poll(data);
    if (wl_event_source_timer_update(synapse_fb_mode_timer, 250) < 0)
        wlr_log_errno(WLR_ERROR, "SYNAPSE_DISPLAY cannot reschedule poll");
    return 0;
}
