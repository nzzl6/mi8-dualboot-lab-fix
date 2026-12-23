#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#define DWC3_PACKET_MAX 4096u
#define MIN(a,b) ((a)<(b)?(a):(b))
typedef int socket_t;
static int mi8_usb_stage, usb_generation, opens, closes, dwc_dummy;
#define usb_dev (&dwc_dummy)
static size_t avail, reply;
static uint8_t frame[128], output[4096];
static bool online, respond;
static void hakios_usbmux_host(bool up){ online=up; }
static void sock_close(int s){assert(s==1); closes++;}
static int sock_socket(int a,int b,int c,void*d,void*e,int*s){*s=1;return 0;}
static int sock_connect(int s,const struct sockaddr *a,int b){
    const struct sockaddr_in *sin=(const void*)a;
    assert(ntohs(sin->sin_port)==62078 && ntohl(sin->sin_addr.s_addr)==INADDR_LOOPBACK);
    opens++; return 0;
}
static int sock_send(int s,struct msghdr *m,int flags,size_t *n){
    assert(m->msg_iov->iov_len==3 && !memcmp(m->msg_iov->iov_base,"abc",3));
    *n=3; respond=true; return 0;
}
static int sock_receive(int s,struct msghdr *m,int flags,size_t *n){
    if(!respond)return EWOULDBLOCK;
    memcpy(m->msg_iov->iov_base,"def",3); *n=3; respond=false; return 0;
}
static bool dwc3_packet_room(int *d,size_t n){return true;}
static int dwc3_send_packet(int *d,const void *b,size_t n){
    assert(n<=sizeof(output));memcpy(output,b,n);reply=n;return 0;
}
static size_t dwc3_read(int*d,void*b,size_t max){
    size_t n=avail;assert(n<=max);memcpy(b,frame,n);avail=0;return n;
}
#include "lockdown.inc"
int main(void){
    ld_put(frame+4,20);ld_put(frame+8,1);avail=5;ld_pump();assert(!reply);
    memmove(frame,frame+5,15);avail=15;ld_pump();assert(reply==20 && online);
    memset(frame,0,sizeof(frame));ld_put(frame,6);ld_put(frame+4,28);
    ld_put(frame+8,(42u<<16)|123);frame[20]=0x50;frame[21]=2;frame[23]=16;
    avail=28;ld_pump();assert(!opens && output[21]==4);
    ld_put(frame+8,(42u<<16)|LD_PORT);avail=28;ld_pump();
    assert(opens==1 && output[21]==0x12);
    ld_put(frame+4,31);ld_put(frame+12,1);ld_put(frame+16,1);frame[21]=16;
    memcpy(frame+28,"abc",3);avail=31;ld_pump();
    assert(reply==31 && !memcmp(output+28,"def",3));
    usb_generation++;ld_pump();assert(!online && closes==1 && !ld_used);
    avail=31;ld_pump();assert(opens==1);
    puts("PASS split version, port policy, SYN, bidirectional transfer, disconnect");
}
