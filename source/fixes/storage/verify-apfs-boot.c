/* RAM acceptance probe. Touch only a run-specific, exclusively created test file. */
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <errno.h>
int main(int argc,char **argv){
    if(argc!=2 || strlen(argv[1])!=32 || strspn(argv[1],"0123456789abcdef")!=32)return 2;
    char path[128],data[4096],readback[4096];
    snprintf(path,sizeof(path),"/private/var/tmp/mi8-ufs-%s",argv[1]);
    struct statfs mount;
    if(statfs("/private/var/tmp",&mount)||strcmp(mount.f_fstypename,"apfs")||
       !strstr(mount.f_mntfromname,"ufs_darwin_var")){fprintf(stderr,"mi8-ufs-test: unexpected mount, skipped\n");return 3;}
    for(int i=0;i<4096;i++) data[i]=argv[1][i%32]^(i>>4);
    int fd=open(path,O_CREAT|O_EXCL|O_RDWR|O_NOFOLLOW,0600);
    int first=fd>=0;
    if(first){
        if(write(fd,data,sizeof(data))!=sizeof(data)||fsync(fd)||close(fd)){
            perror("mi8-ufs-test: write/sync");return 4;
        }
    }else if(errno!=EEXIST){perror("mi8-ufs-test: create");return 5;}
    fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    struct stat st;
    if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size!=sizeof(data)||
       st.st_uid!=getuid()||st.st_nlink!=1||read(fd,readback,sizeof(data))!=sizeof(data)||
       memcmp(data,readback,sizeof(data))){fprintf(stderr,"mi8-ufs-test: verification failed\n");return 6;}
    close(fd);
    if(!first&&unlink(path)){perror("mi8-ufs-test: cleanup");return 7;}
    fprintf(stderr,"mi8-ufs-test: %s 4096 bytes OK\n",first?"create sync reopen":"prior boot readback cleanup");
    return 0;
}
