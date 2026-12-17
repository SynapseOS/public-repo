// jobs.c: задания резервного копирования и терминальное меню
// Автор: Елчинян Арен Артурович, 2026. x86_64, POSIX, утилиты SynapseOS
// Первое и последнее изменение: 17.12.2026. Доступ: общедоступный
#define _XOPEN_SOURCE 700
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <errno.h>
#include <limits.h>
#include <ctype.h>

static int valid(const char *s) {
    if (!*s || strlen(s)>64) return 0;
    for (;*s;s++) if (!isalnum((unsigned char)*s) && *s!='-' && *s!='_') return 0;
    return 1;
}
static int schedule(const char *s) {
    int h,m;char end;
    return !strcmp(s,"off") || (strlen(s)==5 && s[2]==':' &&
        strspn(s,"0123456789:")==5 && sscanf(s,"%2d:%2d%c",&h,&m,&end)==2 &&
        h>=0 && h<24 && m>=0 && m<60);
}
static int check(int count,char **args) {
    if(count<3 || count>102 || !schedule(args[0])) return 1;
    for(int i=1;i<count;i++) {
        char *p=args[i];
        if(!*p || strpbrk(p,"\r\n") || strlen(p)>=PATH_MAX) return 1;
        if(i==1 && (!strncmp(p,"sftp:",5)||!strncmp(p,"rclone:",7)||!strncmp(p,"s3:",3))) {
            if(strstr(p,"://") && strchr(p,'@')) return 1;
            continue;
        }
        if(*p!='/') return 1;
    }
    return 0;
}
static int save(const char *name,int n,char **v) {
    if(!valid(name)||check(n,v)) return 1;
    char tmp[]=".new-XXXXXX";
    int fd=mkstemp(tmp);
    if(fd<0) return 1;
    FILE *f=fdopen(fd,"w");
    if(!f){close(fd);unlink(tmp);return 1;}
    for(int i=0;i<n;i++)fprintf(f,"%s\n",v[i]);
    int bad=ferror(f)||fflush(f)||fsync(fd);
    if(fclose(f)||bad||rename(tmp,name)){unlink(tmp);return 1;}
    return 0;
}
static int child(char **args) {
    pid_t pid=fork();
    if(pid<0)return 1;
    if(!pid){execv(args[0],args);perror(args[0]);_exit(127);}
    int st;
    while(waitpid(pid,&st,0)<0) if(errno!=EINTR)return 1;
    return WIFEXITED(st)?WEXITSTATUS(st):1;
}
static int run(const char *name,int due) {
    if(!valid(name))return 1;
    int fd=open(name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return 1;
    struct stat st;
    struct flock lock={.l_type=F_WRLCK,.l_whence=SEEK_SET};
    char guard[80];snprintf(guard,sizeof guard,".%s.lock",name);
    int lk=open(guard,O_CREAT|O_RDWR|O_NOFOLLOW,0600);
    int rc=1,n=0;
    FILE *f=fdopen(fd,"r");
    char *v[103]={0}, *cmd[112]={0};
    if(!f){close(fd);if(lk>=0)close(lk);return 1;}
    if(lk<0||fcntl(lk,F_SETLK,&lock)||fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size>102*PATH_MAX)goto out;
    while(n<103){
        size_t size=0;
        ssize_t len=getline(&v[n],&size,f);
        if(len<0)break;
        if(!len||v[n][len-1]!='\n')goto out;
        v[n++][len-1]=0;
    }
    if(ferror(f)||check(n,v))goto out;
    time_t now=time(NULL);
    char clock[6],day[12],last[12]={0};
    struct tm *tm=localtime(&now);
    if(!tm||!strftime(clock,sizeof clock,"%H:%M",tm)||!strftime(day,sizeof day,"%Y-%m-%d",tm))goto out;
    if(due) {
        if(read(lk,last,10)<0)goto out;
        if(!strcmp(v[0],"off")||strcmp(clock,v[0])<0||!strcmp(day,last)){rc=0;goto out;}
    }
    if(v[1][0]=='/'){
        char dest[PATH_MAX],dir[PATH_MAX],src[PATH_MAX];
        if(!realpath(v[1],dir))goto out;
        for(int i=2;i<n;i++){
            if(!realpath(v[i],src)||!strcmp(src,"/"))goto out;
            size_t len=strlen(src);
            if(!strncmp(dir,src,len)&&(dir[len]==0||dir[len]=='/'))goto out;
        }
        if(snprintf(dest,sizeof dest,"%s/%s-%ld.tar",dir,name,(long)now)>=(int)sizeof dest)goto out;
        cmd[0]="/bin/backup";cmd[1]="create";cmd[2]=dest;
        for(int i=2;i<n;i++)cmd[i+1]=v[i]+1;
        rc=child(cmd);
        if(!rc){cmd[1]="test";cmd[3]=NULL;rc=child(cmd);}
    }else{
        if(!getenv("RESTIC_PASSWORD_FILE")){fprintf(stderr,"RESTIC_PASSWORD_FILE required\n");goto out;}
        cmd[0]="/bin/restic";cmd[1]="-r";cmd[2]=v[1];cmd[3]="backup";cmd[4]="--tag";cmd[5]=(char*)name;cmd[6]="--";
        for(int i=2;i<n;i++)cmd[i+5]=v[i];
        rc=child(cmd);
    }
    if(!rc && (lseek(lk,0,SEEK_SET)<0||write(lk,day,10)!=10||fsync(lk)))rc=1;
out:
    for(int i=0;i<103;i++)free(v[i]);
    fclose(f);if(lk>=0)close(lk);return rc;
}
static int each(int due) {
    DIR *d=opendir(".");
    if(!d)return 1;
    struct dirent *e;int rc=0;
    while((e=readdir(d)))if(valid(e->d_name)){
        if(due){if(run(e->d_name,1))rc=1;}
        else puts(e->d_name);
    }
    closedir(d);return rc;
}
static char *ask(const char *prompt) {
    char *s=NULL;size_t len=0;
    printf("%s",prompt);fflush(stdout);
    if(getline(&s,&len,stdin)<0){free(s);return NULL;}
    s[strcspn(s,"\r\n")]=0;return s;
}
static int tui(void) {
    for(;;){
        puts("\nSynapse Backup   |   Задания");
        each(0);
        char *choice=ask("[1] Создать/изменить  [2] Запустить  [0] Выход > ");
        if(!choice)return 0;
        int action=choice[0];free(choice);
        if(action=='0')return 0;
        if(action!='1'&&action!='2')continue;
        char *name=ask("Имя (A-Z, a-z, 0-9, _, -) > ");
        if(!name)return 0;
        int rc=1;
        if(action=='2')rc=run(name,0);
        else{
            char *v[102]={0};int n=0;
            while(n<102){
                v[n]=ask(n==0?"Ежедневно HH:MM или off > ":n==1?"Каталог или репозиторий > ":"Путь (пусто — сохранить) > ");
                if(!v[n])break;
                if(!*v[n]){rc=save(name,n,v);free(v[n]);break;}
                n++;
            }
            if(n==102)rc=save(name,n,v);
            while(n)free(v[--n]);
        }
        puts(rc?"Ошибка задания":"Готово");free(name);
    }
}
int backup_jobs(int argc,char **argv) {
    const char *home=getenv("HOME");
    if(!home||*home!='/'||geteuid()!=getuid()||chdir(home))return 1;
    umask(077);
    if(mkdir(".synapse-backup",0700)&&errno!=EEXIST)return 1;
    int fd=open(".synapse-backup",O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    struct stat s;
    if(fd<0||fstat(fd,&s)||s.st_uid!=getuid()||(s.st_mode&077)||fchdir(fd))return 1;
    close(fd);
    if(argc==2&&!strcmp(argv[1],"-t"))return tui();
    if(argc<3)return 1;
    if(argc==3&&!strcmp(argv[2],"list"))return each(0);
    if(argc==3&&!strcmp(argv[2],"due"))return each(1);
    if(argc==4&&!strcmp(argv[2],"run"))return run(argv[3],0);
    if(argc>=7&&!strcmp(argv[2],"save"))return save(argv[3],argc-4,argv+4);
    return 1;
}
