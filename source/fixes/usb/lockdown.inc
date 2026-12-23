/* Superseded kernel-side bridge used only by 20261222-usb3-kmux.  kernel.py
 * now keeps the reference userspace daemon and changes only the TCP peer
 * identity.  Kept as the record of the first candidate that answered 62078.
 *
 * USB device mux for the system lockdown endpoint. Only the DWC3 worker
 * supplies frames. No userspace packet injection, arbitrary forwarding,
 * plist interpretation or trust decisions here. */
#include <sys/socket.h>
#include <sys/kpi_socket.h>
#include <netinet/in.h>

#define LD_PORT 62078
#define LD_SLOTS 8
#define LD_WINDOW 32768
struct ld_flow {
    socket_t socket;
    uint16_t host;
    uint32_t tx, rx, ack, window, used, advertised;
    uint8_t pending[LD_WINDOW];
};
static struct ld_flow ld_flows[LD_SLOTS];
static uint8_t ld_in[65536], ld_out[DWC3_PACKET_MAX];
static size_t ld_used;
static uint32_t ld_generation;
static uint16_t ld_tx, ld_rx;
static bool ld_online, ld_v2;

static uint32_t ld_get(const uint8_t *p)
{
    return ((uint32_t)p[0]<<24) | ((uint32_t)p[1]<<16) | (p[2]<<8) | p[3];
}
static void ld_put(uint8_t *p, uint32_t v)
{
    p[0]=v>>24; p[1]=v>>16; p[2]=v>>8; p[3]=v;
}

static void ld_close(struct ld_flow *f)
{
    if (f->socket) sock_close(f->socket);
    memset(f, 0, sizeof(*f));
}

static void ld_reset(void)
{
    for (unsigned i=0; i<LD_SLOTS; i++)
        if (ld_flows[i].socket) ld_close(&ld_flows[i]);
    if (ld_online) hakios_usbmux_host(false);
    ld_online = ld_v2 = false;
    ld_tx = ld_rx = 0;
}

/* Called only by usb_thread, with room reserved before consuming a frame. */
static void ld_reply(struct ld_flow *f, uint16_t src, uint16_t dst,
                     uint32_t ack, unsigned flags, size_t bytes)
{
    unsigned h = ld_v2 ? 16 : 8;
    uint8_t *t = ld_out+h;
    memset(ld_out, 0, h+20);
    ld_put(ld_out, 6);
    ld_put(ld_out+4, h+20+bytes);
    if (ld_v2) {
        ld_put(ld_out+8, 0xfeedface);
        ld_put(ld_out+12, ((uint32_t)ld_tx++ << 16) | ld_rx);
    }
    ld_put(t, ((uint32_t)src<<16) | dst);
    ld_put(t+8, ack);
    t[12]=0x50; t[13]=flags;
    if (f) {
        ld_put(t+4, f->tx);
        f->advertised = (LD_WINDOW-f->used) >> 8;
        t[15] = f->advertised;
        f->tx += bytes + !!(flags & 2);
    }
    if (dwc3_send_packet(usb_dev, ld_out, h+20+bytes))
        mi8_usb_stage = -91;
}

static void ld_drop(struct ld_flow *f)
{
    ld_reply(NULL, LD_PORT, f->host, f->rx, 4, 0);
    ld_close(f);
}

static void ld_input(const uint8_t *p, size_t len)
{
    uint32_t proto = ld_get(p);
    if (!proto && len >= 16) {
        ld_reset();
        uint8_t version[20] = {0};
        ld_put(version+4, 20);
        ld_put(version+8, ld_get(p+8)==1 ? 1 : 2);
        if (!dwc3_send_packet(usb_dev, version, sizeof(version))) {
            ld_online = true;
            hakios_usbmux_host(true);
            mi8_usb_stage = 120;
        }
        return;
    }
    if (!ld_online) return;
    if (proto == 2 && !ld_v2) { ld_v2 = true; return; }
    unsigned h = ld_v2 ? 16 : 8;
    if (proto != 6 || len < h+20) return;
    if (ld_v2) {
        if (ld_get(p+8) != 0xfeedface) return;
        ld_rx = ld_get(p+12)>>16;
    }
    const uint8_t *t = p+h;
    unsigned off = (t[12]>>4)*4;
    if (off < 20 || off > len-h) return;
    uint16_t host = ld_get(t)>>16, port = ld_get(t);
    unsigned flags = t[13];
    uint32_t seq = ld_get(t+4), ack = ld_get(t+8);
    uint32_t win = ((uint32_t)t[14]<<16) | (t[15]<<8);
    struct ld_flow *f = NULL, *slot = NULL;
    for (unsigned i=0; i<LD_SLOTS; i++) {
        if (!ld_flows[i].socket) slot = &ld_flows[i];
        else if (ld_flows[i].host==host && port==LD_PORT) f=&ld_flows[i];
    }
    if (flags & 4) { if (f) ld_close(f); return; }
    if (flags == 2 && port == LD_PORT && (f || slot)) {
        if (f) ld_close(f); else f=slot;
        struct sockaddr_in addr = { .sin_len=sizeof(addr), .sin_family=AF_INET,
            .sin_port=htons(LD_PORT), .sin_addr.s_addr=htonl(INADDR_LOOPBACK) };
        hakios_usbmux_host(true);
        if (sock_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP, NULL, NULL, &f->socket) ||
            sock_connect(f->socket, (const struct sockaddr *)&addr, 0)) {
            ld_close(f);
            mi8_usb_stage = -92;
            ld_reply(NULL,port,host,seq+1,4,0);
            return;
        }
        f->host=host; f->window=win; f->rx=seq+1;
        ld_reply(f,port,host,f->rx,0x12,0);
        mi8_usb_stage = 121;
        return;
    }
    if (!f) { ld_reply(NULL,port,host,seq+!!(flags&2),4,0); return; }
    if ((flags & ~8u)!=16 || (uint32_t)(ack-f->ack) > (uint32_t)(f->tx-f->ack)) {
        ld_drop(f); return;
    }
    f->ack=ack; f->window=win;
    size_t n = len-h-off;
    if (!n) return;
    if (seq!=f->rx || n > LD_WINDOW-f->used) { ld_drop(f); return; }
    memcpy(f->pending+f->used,t+off,n);
    f->used+=n; f->rx+=n;
    ld_reply(f,port,host,f->rx,16,0);
}

static void ld_pump(void)
{
    if (ld_generation!=usb_generation) {
        ld_reset(); ld_used=0; ld_generation=usb_generation;
    }
    ld_used += dwc3_read(usb_dev, ld_in+ld_used, sizeof(ld_in)-ld_used);
    size_t pos=0;
    while (ld_used-pos >= 8 && dwc3_packet_room(usb_dev, DWC3_PACKET_MAX)) {
        uint32_t n=ld_get(ld_in+pos+4);
        if (n<8 || n>sizeof(ld_in)) { ld_reset(); ld_used=0; return; }
        if (n>ld_used-pos) break;
        ld_input(ld_in+pos,n);
        pos+=n;
    }
    if (pos) { ld_used-=pos; memmove(ld_in,ld_in+pos,ld_used); }
    for (unsigned i=0; i<LD_SLOTS; i++) {
        struct ld_flow *f=&ld_flows[i];
        if (!f->socket || !dwc3_packet_room(usb_dev,DWC3_PACKET_MAX)) continue;
        struct iovec vec = { .iov_base=f->pending, .iov_len=f->used };
        struct msghdr msg = { .msg_iov=&vec, .msg_iovlen=1 };
        size_t n=0;
        if (f->used) {
            int e=sock_send(f->socket,&msg,MSG_DONTWAIT,&n);
            if (e && e!=EWOULDBLOCK) { ld_drop(f); mi8_usb_stage=-93; continue; }
            if (n && n<=f->used) {
                f->used-=n; memmove(f->pending,f->pending+n,f->used);
                mi8_usb_stage=122;
                if (!f->advertised && LD_WINDOW-f->used>=256) {
                    ld_reply(f,LD_PORT,f->host,f->rx,16,0); continue;
                }
            }
        }
        uint32_t flight=f->tx-f->ack;
        if (flight>=f->window) continue;
        vec.iov_base=ld_out+(ld_v2 ? 36 : 28);
        vec.iov_len=MIN(f->window-flight,DWC3_PACKET_MAX-36);
        n=0;
        int e=sock_receive(f->socket,&msg,MSG_DONTWAIT,&n);
        if (e==EWOULDBLOCK) continue;
        if (e || !n) { ld_drop(f); mi8_usb_stage=-94; continue; }
        ld_reply(f,LD_PORT,f->host,f->rx,16,n);
        mi8_usb_stage=123;
    }
}
