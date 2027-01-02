// Run locally with the setup include paths. No network or installed state.
#include "../apps/apps/setup/analytics.c"
#include <assert.h>

struct package *installed[MAXPKG], *chosen[MAXPKG];
int ninstalled, nchosen, nrepo;
struct repo repos[MAXREPO];
static char payload[4096];
int tls_init(struct tls *t,int s,const char *cert,const char *key) {return 0;}
int tls_connect(struct tls *t,const char *host,const char *port) {
    assert(!strcmp(host,"synapseos.ru") && !strcmp(port,"443"));return 0;
}
int tls_write_all(struct tls *t,const void *p,size_t n) {
    assert(n<sizeof payload);
    memcpy(payload,p,n);payload[n]=0;
    return 0;
}
int tls_read(struct tls *t,void *buf,size_t len) {
    const char reply[]="HTTP/1.1 204 No Content\r\n\r\n";
    assert(len>=sizeof reply);memcpy(buf,reply,sizeof reply);return sizeof reply-1;
}
void tls_free(struct tls *t) {}
int package_same(struct package *a,struct package *b){return !strcmp(a->version,b->version);}
int main(void) {
    static struct package a={.name="bash",.version="5.1",.repo=0};
    static struct package b={.name="bash",.version="5.0",.installed=1,.url="official"};
    static struct package c={.name="winconsole",.version="0.1",.repo=1};
    static struct package d={.name="gcc",.version="9",.installed=1,.url="official"};
    static struct package e={.name="my-local-package",.version="1.0",.repo=0};
    strcpy(repos[0].id,"official");repos[0].official=1;nrepo=2;
    chosen[0]=&a;chosen[1]=&c;chosen[2]=&e;nchosen=3;
    installed[0]=&b;installed[1]=&d;ninstalled=2;
    struct choice mode={.level='b'};
    report(&mode);
    assert(strstr(payload,"\"counts\":[2,1,0,1]") && strstr(payload,"\"packages\":[]"));
    mode.level='e';report(&mode);
    assert(strstr(payload,"[1,\"bash\",\"5.1\"]") && strstr(payload,"[3,\"gcc\",\"9\"]"));
    assert(!strstr(payload,"winconsole") && !strstr(payload,"my-local-package"));
    puts("PASS counts, detailed public names, removal and private filtering");
}
