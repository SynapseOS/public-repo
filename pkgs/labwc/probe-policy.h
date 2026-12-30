#ifndef SYNAPSE_PROBE_POLICY_H
#define SYNAPSE_PROBE_POLICY_H
#include <stdbool.h>
#include <sys/types.h>
#include <time.h>

struct probe_policy {
    pid_t pid;
    time_t next;
    bool started, hovered, pending;
};

/* The tray icon uses the compositor status. Only the tooltip needs GLX.
 * Prime the settings cache once and coalesce later requests on pointer entry. */
static inline bool probe_due(struct probe_policy *p, time_t now, bool hover, bool changed) {
    if (!p->started) {
        p->started = true;
        p->pending = true;
        p->next = now + 5;
    }
    if (changed || (hover && !p->hovered && !p->pid)) p->pending = true;
    p->hovered = hover;
    if (p->pid || !p->pending || now < p->next) return false;
    p->pending = false;
    p->next = now + 30;
    return true;
}
#endif
