/* RAM-test only. A private FIFO keeps captured sentences separate from hardware. */
#include <sys/stat.h>
#include <sys/wait.h>
#include <spawn.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <signal.h>
#include <fcntl.h>
#include <string.h>
extern char **environ;
static volatile sig_atomic_t done;
static void stop(int sig){(void)sig;done=1;}
int main(void){
    signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGPIPE,SIG_IGN);
    sleep(45);
    if(done)return 0;
    char dir[]="/private/var/tmp/mi8-replay.XXXXXXXX",path[128];
    if(!mkdtemp(dir))return 1;
    snprintf(path,sizeof(path),"%s/gpspipe",dir);
    if(mkfifo(path,0600)){rmdir(dir);return 1;}
    char *args[]={"/redwood/bin/mi8-gnss","--fifo",path,NULL};
    pid_t pid;
    int rc=posix_spawn(&pid,args[0],NULL,NULL,args,environ);
    if(rc){unlink(path);rmdir(dir);return 1;}
    int fd=-1;
    for(int i=0;i<120&&!done;i++){
        fd=open(path,O_WRONLY|O_NONBLOCK|O_NOFOLLOW);
        if(fd>=0)break;
        usleep(100000);
    }
    FILE *f=fopen("/redwood/share/replay.nmea","r");
    unsigned n=0;
    fprintf(stderr,"mi8-replay: recorded data only writer=%d file=%d\n",fd>=0,f!=NULL);
    while(fd>=0&&f&&!done&&n<90){
        char a[128],b[128],pair[256];
        if(feof(f)) rewind(f);
        if(!fgets(a,sizeof(a),f)){rewind(f);if(!fgets(a,sizeof(a),f))break;}
        if(!fgets(b,sizeof(b),f))break;
        int len=snprintf(pair,sizeof(pair),"%s%s",a,b);
        if(len<1||len>=(int)sizeof(pair)||write(fd,pair,len)!=len)break;
        if(++n==1||n%10==0)fprintf(stderr,"mi8-replay: pairs=%u\n",n);
        sleep(2);
    }
    if(f)fclose(f);
    if(fd>=0)close(fd);
    int status=0;
    for(int i=0;i<50;i++){
        if(waitpid(pid,&status,WNOHANG)==pid){pid=-1;break;}
        if(i==20)kill(pid,SIGTERM);
        usleep(100000);
    }
    if(pid>0){kill(pid,SIGKILL);waitpid(pid,&status,0);}
    unlink(path);rmdir(dir);
    fprintf(stderr,"mi8-replay: finished pairs=%u status=%d\n",n,status);
    return n==90&&status==0?0:1;
}
