// Optional setup transaction statistics. No stats, Plus or hardware identifier is reused.
#include "setup.h"
#include "../common/tls/tls.h"
#include <signal.h>
#include <sys/wait.h>

static const char file[] = "/var/lib/setup/analytics-v1";
struct choice { char token[65], level; };

static int random_hex(char *out, size_t count) {
    unsigned char bytes[32];
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return 0;
    ssize_t got = read(fd, bytes, count);
    close(fd);
    if (got != (ssize_t) count) return 0;
    for (size_t i = 0; i < count; ++i) snprintf(out + 2*i, 3, "%02x", bytes[i]);
    return 1;
}

static int load_choice(struct choice *c) {
    int fd = open(file, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) return errno == ENOENT ? 0 : -1;
    struct stat st;
    int ok = !fstat(fd,&st) && S_ISREG(st.st_mode) && !(st.st_mode & 066) &&
             st.st_uid == geteuid() && st.st_size == sizeof *c &&
             read(fd,c,sizeof *c) == sizeof *c && !c->token[64] &&
             strspn(c->token,"0123456789abcdef")==64 &&
             (c->level=='b' || c->level=='e' || c->level=='x');
    close(fd);
    return ok ? 1 : -1;
}

static int send_body(const struct choice *c, const char *body) {
    struct tls t;
    char h[512];
    int n = snprintf(h,sizeof h,
        "POST /api/monitoring/setup HTTP/1.1\r\nHost: synapseos.ru\r\n"
        "Authorization: Bearer %s\r\nContent-Type: application/json\r\n"
        "Content-Length: %zu\r\nConnection: close\r\n\r\n",c->token,strlen(body));
    int rc = tls_init(&t,0,"/etc/ssl/certs/ca-certificates.crt",NULL);
    if (!rc) rc = tls_connect(&t,"synapseos.ru","443");
    if (!rc) rc = tls_write_all(&t,h,n);
    if (!rc) rc = tls_write_all(&t,body,strlen(body));
    size_t pos=0;
    while (!rc && pos<sizeof h-1) {
        int got=tls_read(&t,h+pos,sizeof h-1-pos);
        if (got<=0) break;
        pos+=got;
        h[pos]=0;
        if (strstr(h,"\r\n\r\n")) break;
    }
    tls_free(&t);
    return pos>=13 && strstr(h,"\r\n\r\n") &&
           (!strncmp(h,"HTTP/1.1 204 ",13) || !strncmp(h,"HTTP/1.0 204 ",13));
}

int analytics_command(int argc,char **argv) {
    const char *mode=argc ? argv[0] : "status";
    if (*root || dry_run || geteuid() || argc>1)
        fail("analytics requires root on a running system, without --root or --dry-run");
    mkdirs("/var/lib/setup");
    int fd=open("/var/lib/setup/lock",O_WRONLY|O_CREAT|O_NOFOLLOW,0600);
    if (fd<0 || flock(fd,LOCK_EX|LOCK_NB)) fail("setup is busy");
    struct choice c={0};
    int loaded=load_choice(&c);
    if (loaded<0) fail("invalid analytics state");
    if (!strcmp(mode,"status")) {
        puts(!loaded ? "off" : c.level=='x' ? "off; retry withdrawal" :
             c.level=='e' ? "extended" : "basic");
        return 0;
    }
    int off=!strcmp(mode,"off");
    if (!off && strcmp(mode,"basic") && strcmp(mode,"extended"))
        fail("setup analytics [status|basic|extended|off]");
    if (off && !loaded) return 0;
    if (!off) {
        if (c.level=='x') fail("retry setup analytics off first");
        puts("Optional reports to synapseos.ru: random setup key, event ID and package counts.\n"
             "Extended also includes up to 32 public package names and versions.\n"
             "Reports: 30 days. Withdraw: setup analytics off. https://synapseos.ru/p#setup");
        char answer[16];
        printf("Enable %s? Type yes to consent: ",mode);
        fflush(stdout);
        if (!fgets(answer,sizeof answer,stdin) || strcmp(answer,"yes\n")) return 1;
        if (!loaded && !random_hex(c.token,32)) fail("cannot create analytics key");
    }
    c.level='x';
    const char *next="/var/lib/setup/analytics-v1.next";
    write_bytes(next,&c,sizeof c,0600);
    if (rename(next,file)) fail("cannot pause analytics");
    char body[80];
    snprintf(body,sizeof body,"{\"v\":1,\"level\":\"%s\"}",mode);
    if (!send_body(&c,body)) fail("analytics paused; retry setup analytics off");
    if (off) {
        if (unlink(file)) fail("cannot remove analytics state");
    } else {
        c.level=mode[0];
        write_bytes(next,&c,sizeof c,0600);
        if (rename(next,file)) fail("cannot save analytics choice");
    }
    puts(mode);
    return 0;
}

struct totals { int count[4], listed; char list[3100]; };
static void add(struct totals *t,int op,struct package *p,int extended) {
    static const char *const names[]={
#include "analytics-public.inc"
        NULL
    };
    ++t->count[op];
    if (!extended || t->listed>=32) return;
    if (p->installed ? strcmp(p->url,"official") :
        (p->repo<0 || p->repo>=nrepo || !repos[p->repo].official ||
         strcmp(repos[p->repo].id,"official"))) return;
    if (*p->version<'0' || *p->version>'9' || strlen(p->version)>31 ||
        strspn(p->version,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.+_~-")!=strlen(p->version)) return;
    for (int i=0;names[i];i++) if (!strcmp(p->name,names[i])) {
        size_t used=strlen(t->list);
        if (used+strlen(p->name)+strlen(p->version)+18>=sizeof t->list) return;
        snprintf(t->list+used,sizeof t->list-used,"%s[%d,\"%s\",\"%s\"]",
                 t->listed++ ? "," : "",op,names[i],p->version);
        return;
    }
}

static void report(const struct choice *c) {
    struct totals t={0};
    for (int i=0;i<nchosen;i++) {
        struct package *p=chosen[i], *old=NULL;
        if (p->installed) continue;
        for (int j=0;j<ninstalled;j++)
            if (!strcmp(p->name,installed[j]->name)) old=installed[j];
        if (old && package_same(old,p) && !p->reinstall) continue;
        add(&t,p->reinstall ? 2 : old ? 1 : 0,p,c->level=='e');
    }
    for (int i=0;i<ninstalled;i++) {
        int j=0;
        while (j<nchosen && strcmp(installed[i]->name,chosen[j]->name)) j++;
        if (j==nchosen) add(&t,3,installed[i],c->level=='e');
    }
    char id[33],body[3600];
    if (!(t.count[0]+t.count[1]+t.count[2]+t.count[3]) || !random_hex(id,16)) return;
    snprintf(body,sizeof body,"{\"v\":1,\"event\":\"%s\",\"counts\":[%d,%d,%d,%d],\"packages\":[%s]}",
             id,t.count[0],t.count[1],t.count[2],t.count[3],t.list);
    (void)send_body(c,body);
}

void analytics_completed(void) {
    struct choice c;
    if (*root || dry_run || geteuid() || load_choice(&c)!=1 || c.level=='x') return;
    // A report failure must never change transaction status or run recovery.
    pid_t pid=fork();
    if (!pid) {
        signal(SIGALRM,SIG_DFL);
        alarm(5);
        report(&c);
        _exit(0);
    }
    if (pid>0) while (waitpid(pid,NULL,0)<0 && errno==EINTR) {}
}
