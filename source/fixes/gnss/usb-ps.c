#include <sys/types.h>
#include <sys/sysctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
int main(void) {
    int mib[]={CTL_KERN,KERN_PROC,KERN_PROC_ALL,0};
    for(unsigned seq=0;seq<720;seq++,sleep(5)){
        size_t n=0;
        if(sysctl(mib,4,NULL,&n,NULL,0)||n>8*1024*1024){perror("usb-ps"); continue;}
        n+=64*sizeof(struct kinfo_proc);
        struct kinfo_proc *p=malloc(n);
        if(!p) return 1;
        if(sysctl(mib,4,p,&n,NULL,0)){perror("usb-ps"); free(p); continue;}
        char buf[512]; int k=snprintf(buf,sizeof(buf),"usb-ps: sample=%u total=%zu",seq,n/sizeof(*p));
        for(size_t j=0;j<n/sizeof(*p)&&k<450;j++){
            const char *s=p[j].kp_proc.p_comm;
            if(!strncmp(s,"mi8-gnss",8)||!strcmp(s,"locationd")||!strcmp(s,"lockdownd")||!strcmp(s,"SpringBoard"))
                k+=snprintf(buf+k,sizeof(buf)-k," %.16s=%d",s,p[j].kp_proc.p_pid);
        }
        fprintf(stderr,"%s\n",buf);
        free(p);
    }
    return 0;
}
