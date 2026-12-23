/* SPDX-License-Identifier: MIT */
#ifndef MI8_SLPI_HOSTRPC_H
#define MI8_SLPI_HOSTRPC_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define MI8_HRPC_FILES 768u
#define MI8_HRPC_FDS 16u
#define MI8_HRPC_PATH 256u
#define MI8_HRPC_MAX_ARCHIVE (2u * 1024u * 1024u)
struct mi8_hrpc_file { const char *path; const uint8_t *data; uint32_t bytes; };
struct mi8_hrpc_fd { uint32_t token, file, offset; bool directory; char path[MI8_HRPC_PATH]; };
struct mi8_hrpc_host {
 struct mi8_hrpc_file files[MI8_HRPC_FILES];
 struct mi8_hrpc_fd fds[MI8_HRPC_FDS];
 uint32_t file_count, next_token, requests, failures;
 char last_path[MI8_HRPC_PATH];
};
/* Archive memory is immutable and must outlive the host. No host filesystem access. */
bool mi8_hrpc_init(struct mi8_hrpc_host *, const void *archive, size_t bytes);
/* Encoded listener buffers: LE32 length, align nonempty data to 8 bytes.
 * Followed by one LE32 requested output capacity for each output buffer.
 * Scalars carry method/input/output counts, never host pointers or handles.
 * Every request returns a bounded AEE status, including unknown procedures. */
uint32_t mi8_hrpc_dispatch(struct mi8_hrpc_host *, uint32_t handle, uint32_t scalars,
 const void *request, size_t bytes, void *reply, size_t capacity, size_t *reply_bytes);
#endif
/* SPDX-License-Identifier: MIT */
/* Independent bounded implementation of the public FastRPC listener wire ABI. */

#ifdef KERNEL
#include <libkern/libkern.h>
#else
#include <string.h>
#endif
#define HR_BAD 14u
#define HR_UNSUPPORTED 20u
#define HR_MISSING 39u
#define HR_HANDLES 45u
#define HR_SMALL 38u
struct hr_view { const uint8_t *p; size_t n; };
static uint32_t hr_u32(const uint8_t *p) {
 return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static void hr_put(uint8_t *p,uint64_t v,unsigned n) {for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static bool hr_path(const char *p,size_t n) {
 if(!n || n>=MI8_HRPC_PATH || p[0]!='/')return false;
 for(size_t i=0;i<n;i++) {
  unsigned char c=(unsigned char)p[i];
  if(c<32 || c>126 || c=='\\')return false;
  if(c=='/' && i+1<n && p[i+1]=='/')return false;
  if((i==0 || p[i-1]=='/') && p[i]=='.' &&
     (i+1==n || p[i+1]=='/' || (p[i+1]=='.' && (i+2==n || p[i+2]=='/'))))return false;
 }
 return true;
}
bool mi8_hrpc_init(struct mi8_hrpc_host *h,const void *archive,size_t n) {
 if(!h)return false;
 memset(h,0,sizeof(*h));
 if(!archive || n<12 || n>MI8_HRPC_MAX_ARCHIVE)return false;
 const uint8_t *p=archive;
 if(memcmp(p,"SSCRPC01",8))return false;
 uint32_t count=hr_u32(p+8);size_t at=12;
 if(!count || count>MI8_HRPC_FILES)return false;
 for(uint32_t i=0;i<count;i++) {
  if(n-at<8)goto bad;
  uint32_t pathbytes=(uint32_t)p[at]|(uint32_t)p[at+1]<<8;
  uint32_t flags=(uint32_t)p[at+2]|(uint32_t)p[at+3]<<8,bytes=hr_u32(p+at+4);at+=8;
  if(flags || pathbytes<2 || pathbytes>MI8_HRPC_PATH || pathbytes>n-at)goto bad;
  const char *name=(const char *)p+at;
  if(name[pathbytes-1] || memchr(name,0,pathbytes-1) || !hr_path(name,pathbytes-1))goto bad;
  at+=pathbytes;
  if(bytes>65536 || bytes>n-at)goto bad;
  for(uint32_t j=0;j<i;j++)if(!strcmp(h->files[j].path,name))goto bad;
  h->files[i]=(struct mi8_hrpc_file){name,p+at,bytes};at+=bytes;
 }
 if(at!=n)goto bad;
 h->file_count=count;return true;
bad:
 memset(h,0,sizeof(*h));return false;
}
static bool hr_decode(uint32_t sc,const uint8_t *p,size_t n,struct hr_view v[8],unsigned *ni,unsigned *no,size_t limits[2]) {
 *ni=(sc>>16)&255;*no=(sc>>8)&255;
 if((sc&255) || *ni>8 || *no>2 || (sc>>29))return false;
 size_t at=0;
 for(unsigned i=0;i<*ni;i++) {
  if(n-at<4)return false;
  uint32_t bytes=hr_u32(p+at);at+=4;
  if(bytes) {size_t padding=(8-(at&7))&7;if(padding>n-at)return false;at+=padding;}
  if(bytes>n-at)return false;
  v[i]=(struct hr_view){p+at,bytes};at+=bytes;
 }
 if(n-at!=4u*(*no))return false;
 for(unsigned i=0;i<*no;i++) {limits[i]=hr_u32(p+at);at+=4;if(limits[i]>65536)return false;}
 return at==n;
}
static bool hr_string(struct hr_view v) {
 return v.n && v.n<=MI8_HRPC_PATH && !v.p[v.n-1] && !memchr(v.p,0,v.n-1);
}
static bool hr_out(uint8_t *p,size_t cap,unsigned count,const size_t sizes[2],const size_t limits[2],uint8_t *v[2],size_t *n) {
 size_t at=0;
 for(unsigned i=0;i<count;i++) {
  if(sizes[i]>limits[i] || at>cap || cap-at<4 || sizes[i]>UINT32_MAX)return false;
  at+=4;
  if(sizes[i]) {size_t pad=(8-(at&7))&7;if(pad>cap-at)return false;at+=pad;}
  if(sizes[i]>cap-at)return false;
  at+=sizes[i];
 }
 if(at && !p)return false;
 if(at)memset(p,0,at);
 at=0;
 for(unsigned i=0;i<count;i++) {
  hr_put(p+at,sizes[i],4);at+=4;if(sizes[i])at=(at+7)&~(size_t)7;
  v[i]=p+at;at+=sizes[i];
 }
 *n=at;return true;
}
static int hr_find(struct mi8_hrpc_host *h,const char *path) {
 for(unsigned i=0;i<h->file_count;i++)if(!strcmp(h->files[i].path,path))return (int)i;
 return -1;
}
static bool hr_directory(struct mi8_hrpc_host *h,const char *path) {
 size_t n=strlen(path);if(!hr_path(path,n))return false;
 while(n>1 && path[n-1]=='/')n--;
 if(n==1)return h->file_count>0;
 for(unsigned i=0;i<h->file_count;i++)
  if(!strncmp(h->files[i].path,path,n) && h->files[i].path[n]=='/')return true;
 return false;
}
static struct mi8_hrpc_fd *hr_fd(struct mi8_hrpc_host *h,uint32_t token) {
 for(unsigned i=0;i<MI8_HRPC_FDS;i++)if(token && h->fds[i].token==token)return &h->fds[i];
 return NULL;
}
static struct mi8_hrpc_fd *hr_new(struct mi8_hrpc_host *h) {
 if(h->next_token==UINT32_MAX)return NULL;
 for(unsigned i=0;i<MI8_HRPC_FDS;i++)if(!h->fds[i].token) {
  memset(&h->fds[i],0,sizeof(h->fds[i]));h->fds[i].token=++h->next_token;return &h->fds[i];
 }
 return NULL;
}
static int hr_resolve(struct mi8_hrpc_host *h,const char *name) {
 static const char *const roots[]={"/vendor/lib/rfsa/adsp/","/vendor/etc/sensors/","/persist/sensors/registry/","/persist/sensors/registry/config/","/persist/sensors/registry/registry/"};
 if(name[0]=='/')return hr_path(name,strlen(name))?hr_find(h,name):-1;
 if(strchr(name,'/') || !*name || !strcmp(name,".") || !strcmp(name,".."))return -1;
 char path[MI8_HRPC_PATH];
 for(unsigned i=0;i<sizeof(roots)/sizeof(roots[0]);i++) {
  size_t a=strlen(roots[i]),b=strlen(name);if(a+b>=sizeof(path))continue;
  memcpy(path,roots[i],a);memcpy(path+a,name,b+1);
  int found=hr_find(h,path);if(found>=0)return found;
 }
 return -1;
}
static uint32_t hr_dispatch(struct mi8_hrpc_host *h,uint32_t handle,uint32_t sc,
 const void *request,size_t n,void *reply,size_t cap,size_t *written) {
 struct hr_view in[8]={{0}};unsigned ni,no;uint8_t *out[2];size_t sizes[2]={0},limits[2]={0};
 if(!hr_decode(sc,request,n,in,&ni,&no,limits))return HR_BAD;
 unsigned method=(sc>>24)&31;
 if(method==31) {
  if(!ni || in[0].n<4)return HR_BAD;
  method=hr_u32(in[0].p);in[0].p+=4;in[0].n-=4;
 }
 if(handle==0) {
  if(method==0) {
   if(ni!=2 || no!=2 || in[0].n!=8 || !hr_string(in[1]) || hr_u32(in[0].p)!=in[1].n)return HR_BAD;
   uint32_t errorbytes=hr_u32(in[0].p+4);if(errorbytes>256)return HR_BAD;
   sizes[0]=8;sizes[1]=errorbytes;
   if(!hr_out(reply,cap,no,sizes,limits,out,written))return HR_SMALL;
   const char *name=(const char *)in[1].p;
   memcpy(h->last_path,name,in[1].n);
   if(!strcmp(name,"apps_std")){hr_put(out[0],1,4);return 0;}
   if(!strcmp(name,"remotectl")){hr_put(out[0],0,4);return 0;}
   hr_put(out[0]+4,UINT32_MAX-4,4);return UINT32_MAX-4;
  }
  if(method==1) {
   if(ni!=1 || no!=2 || in[0].n!=8 || hr_u32(in[0].p+4)>256)return HR_BAD;
   sizes[0]=4;sizes[1]=hr_u32(in[0].p+4);
   return hr_out(reply,cap,no,sizes,limits,out,written)?0:HR_SMALL;
  }
  return HR_UNSUPPORTED;
 }
 if(handle!=1)return HR_UNSUPPORTED;
 if(method==19) {
  if(ni!=5 || no!=1 || in[0].n!=16)return HR_BAD;
  for(unsigned i=1;i<5;i++)if(!hr_string(in[i]) || hr_u32(in[0].p+4*(i-1))!=in[i].n)return HR_BAD;
  const char *env=(const char *)in[1].p,*name=(const char *)in[3].p,*mode=(const char *)in[4].p;
  if(strcmp(env,"ADSP_LIBRARY_PATH") && strcmp(env,"ADSP_AVS_CFG_PATH"))return HR_BAD;
  if(strcmp(mode,"r") && strcmp(mode,"rb"))return 49;
  memcpy(h->last_path,name,in[3].n);
  int file=hr_resolve(h,name);if(file<0)return HR_MISSING;
  sizes[0]=4;if(!hr_out(reply,cap,no,sizes,limits,out,written))return HR_SMALL;
  struct mi8_hrpc_fd *fd=hr_new(h);if(!fd)return HR_HANDLES;
  fd->file=(uint32_t)file;hr_put(out[0],fd->token,4);return 0;
 }
 if(method==3 || method==2 || method==9 || method==4 || method==27 || method==28) {
  unsigned want=method==4?8:method==9?12:method>=27?8:4;
  if(ni!=1 || in[0].n!=want || no!=(method==4?2u:method==28?1u:0u))return HR_BAD;
  if(method>=27 && hr_u32(in[0].p+4))return HR_BAD;
  struct mi8_hrpc_fd *fd=hr_fd(h,hr_u32(in[0].p));if(!fd)return 44;
  if((method>=27)!=fd->directory)return HR_BAD;
  if(method==3 || method==27){memset(fd,0,sizeof(*fd));return 0;}
  if(method==2)return 0;
  if(method==9) {
   uint32_t u=hr_u32(in[0].p+4),whence=hr_u32(in[0].p+8);
   int64_t delta=u<=INT32_MAX?(int64_t)u:-1-(int64_t)(UINT32_MAX-u);
   if(whence>2)return HR_BAD;
   int64_t base=whence==0?0:whence==1?fd->offset:h->files[fd->file].bytes;
   if(base+delta<0 || base+delta>UINT32_MAX)return HR_BAD;
   fd->offset=(uint32_t)(base+delta);return 0;
  }
  if(method==4) {
   uint32_t wantbytes=hr_u32(in[0].p+4);if(wantbytes>65536)return HR_BAD;
   sizes[0]=8;sizes[1]=wantbytes;if(!hr_out(reply,cap,no,sizes,limits,out,written))return HR_SMALL;
   const struct mi8_hrpc_file *f=&h->files[fd->file];
   uint32_t avail=fd->offset>=f->bytes?0:f->bytes-fd->offset;
   uint32_t take=wantbytes<avail?wantbytes:avail;
   if(take)memcpy(out[1],f->data+fd->offset,take);
   fd->offset+=take;hr_put(out[0],take,4);hr_put(out[0]+4,take<wantbytes,4);return 0;
  }
  sizes[0]=264;
  if(!hr_out(reply,cap,no,sizes,limits,out,written))return HR_SMALL;
  size_t prefix=!strcmp(fd->path,"/")?0:strlen(fd->path);
  while(fd->offset<h->file_count) {
   unsigned index=fd->offset++;
   const char *path=h->files[index].path;
   if(strncmp(path,fd->path,prefix) || path[prefix]!='/')continue;
   const char *child=path+prefix+1;
   const char *slash=strchr(child,'/');size_t len=slash?(size_t)(slash-child):strlen(child);
   if(!len || len>=256)continue;
   bool duplicate=false;
   for(unsigned j=0;j<index;j++) {
    const char *other=h->files[j].path;
    if(!strncmp(other,path,prefix+1+len) && (other[prefix+1+len]==0 || other[prefix+1+len]=='/'))duplicate=true;
   }
   if(duplicate)continue;
   memcpy(out[0]+4,child,len);return 0;
  }
  hr_put(out[0]+260,1,4);return 0;
 }
 if(method==26) {
  if(ni!=2 || no!=1 || in[0].n!=4 || !hr_string(in[1]) || hr_u32(in[0].p)!=in[1].n)return HR_BAD;
  const char *path=(const char *)in[1].p;size_t len=strlen(path);
  memcpy(h->last_path,path,in[1].n);
  if(!hr_path(path,len))return HR_BAD;
  while(len>1 && path[len-1]=='/')len--;
  if(!hr_directory(h,path))return HR_MISSING;
  sizes[0]=8;if(!hr_out(reply,cap,no,sizes,limits,out,written))return HR_SMALL;
  struct mi8_hrpc_fd *fd=hr_new(h);if(!fd)return HR_HANDLES;
  fd->directory=true;memcpy(fd->path,path,len);fd->path[len]=0;hr_put(out[0],fd->token,8);return 0;
 }
 if(method==29) {
  if(ni!=2 || no!=0 || in[0].n!=8 || !hr_string(in[1]) || hr_u32(in[0].p)!=in[1].n)return HR_BAD;
  memcpy(h->last_path,in[1].p,in[1].n);
  if(!hr_path((const char *)in[1].p,in[1].n-1))return HR_BAD;
  return hr_directory(h,(const char *)in[1].p)?0:49;
 }
 if(method==31) {
  if(ni!=2 || no!=1 || in[0].n!=4 || !hr_string(in[1]) || hr_u32(in[0].p)!=in[1].n)return HR_BAD;
  memcpy(h->last_path,in[1].p,in[1].n);
  int file=hr_resolve(h,(const char *)in[1].p);
  bool directory=file<0 && hr_directory(h,(const char *)in[1].p);
  if(file<0 && !directory)return HR_MISSING;
  sizes[0]=96;if(!hr_out(reply,cap,no,sizes,limits,out,written))return HR_SMALL;
  hr_put(out[0]+16,(unsigned)file+1,8);hr_put(out[0]+24,directory?0040555:0100444,4);hr_put(out[0]+28,directory?2:1,4);
  hr_put(out[0]+40,directory?0:h->files[file].bytes,8);return 0;
 }
 return HR_UNSUPPORTED;
}
uint32_t mi8_hrpc_dispatch(struct mi8_hrpc_host *h,uint32_t handle,uint32_t sc,
 const void *request,size_t n,void *reply,size_t cap,size_t *written) {
 if(!written)return HR_BAD;
 *written=0;
 if(!h || !h->file_count || (!request && n) || (!reply && cap))return HR_BAD;
 h->last_path[0]=0;h->requests++;
 uint32_t status=hr_dispatch(h,handle,sc,request,n,reply,cap,written);
 if(status){h->failures++;*written=0;}return status;
}
static bool mi8_slpi_stop_requested, mi8_slpi_worker_live;
static bool mi8_slpi_stopping(void) {
 return __atomic_load_n(&mi8_slpi_stop_requested,__ATOMIC_ACQUIRE);
}

/* SPDX-License-Identifier: MIT */
#ifndef REDWOOD_MOTION_H
#define REDWOOD_MOTION_H
#include <stdint.h>
#if defined(__APPLE__) || defined(KERNEL)
#include <sys/ioccom.h>
#else
#include <sys/ioctl.h>
#endif
#define RW_MOTION_VERSION 1u
#define RW_MOTION_ACCEL 1u
#define RW_MOTION_GYRO 2u
#define RW_MOTION_MAG 3u
#define RW_MOTION_AXES_VERIFIED 1u
#define RW_MOTION_MAG_CALIBRATED 2u
/* Sensor-native SI units: m/s^2, rad/s, microtesla; floats transported as bits.
 * time_ns is AP receive time, not an assumed conversion of DSP source_ticks.
 * seq increases per sensor within one provider epoch. */
struct rw_motion_sample {
 uint32_t version, size, kind, accuracy;
 uint64_t time_ns, source_ticks, seq;
 uint32_t value_bits[3], flags;
};
struct rw_motion_state {
 uint32_t version, size, available_mask, reserved;
 struct rw_motion_sample samples[3];
};
#define RW_MOTION_GET_STATE _IOR('M', 1, struct rw_motion_state)
#endif
/* SPDX-License-Identifier: MIT */
#ifndef RW_SSC_PROTOCOL_H
#define RW_SSC_PROTOCOL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct rw_ssc_suid {uint64_t low,high;};
typedef void (*rw_ssc_event_fn)(void *,const struct rw_ssc_suid *,uint32_t,uint64_t,const uint8_t *,size_t);
/* QMI service 400/version 1, SEND_REQ=0x20, TLV1=u16 length + protobuf.
 * Request APSS=1, wakeup=0, zero batching. */
size_t rw_ssc_lookup(uint8_t *,size_t,uint16_t,const char *type);
size_t rw_ssc_stream(uint8_t *,size_t,uint16_t,const struct rw_ssc_suid *,uint32_t rate_float_bits);
bool rw_ssc_events(const uint8_t *,size_t,rw_ssc_event_fn,void *);
bool rw_ssc_vector(const uint8_t *,size_t,uint32_t bits[3],uint32_t *accuracy);
bool rw_ssc_find_suid(const uint8_t *,size_t,const char *,struct rw_ssc_suid *);
struct rw_ssc_wire {
 uint8_t flag;uint16_t tx,result,error;
 const uint8_t *payload;size_t length;
};
bool rw_ssc_unwrap(const void *,size_t,struct rw_ssc_wire *);
#endif
/* SPDX-License-Identifier: MIT */
struct rw_pb_field {uint32_t number,wire;uint64_t value;const uint8_t *data;size_t length;};
struct rw_pb_cursor {const uint8_t *p;size_t n;};
static bool rw_pb_varint(struct rw_pb_cursor *c,uint64_t *v) {
 *v=0;
 for(unsigned i=0;i<10;i++) {
  if(!c->n) return false;
  unsigned b=*c->p++;c->n--;
  if(i==9 && b>1) return false;
  *v|=(uint64_t)(b&127)<<(7*i);
  if(!(b&128)) return true;
 }
 return false;
}
static uint64_t rw_pb_little(const uint8_t *p,unsigned n) {
 uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(i*8);return v;
}
static bool rw_pb_next(struct rw_pb_cursor *c,struct rw_pb_field *f) {
 uint64_t key,length;
 if(!rw_pb_varint(c,&key) || key<8 || key>0xffffffffu) return false;
 memset(f,0,sizeof(*f));f->number=(uint32_t)(key>>3);f->wire=key&7;
 if(f->wire==0)return rw_pb_varint(c,&f->value);
 if(f->wire==1)length=8;
 else if(f->wire==5)length=4;
 else if(f->wire==2){if(!rw_pb_varint(c,&length))return false;}
 else return false;
 if(length>c->n)return false;
 f->data=c->p;f->length=(size_t)length;
 if(f->wire!=2)f->value=rw_pb_little(c->p,(unsigned)length);
 c->p+=length;c->n-=(size_t)length;return true;
}
static bool rw_pb_suid(const uint8_t *p,size_t n,struct rw_ssc_suid *s) {
 struct rw_pb_cursor c={p,n};struct rw_pb_field f;unsigned mask=0;
 while(c.n) {
  if(!rw_pb_next(&c,&f))return false;
  if(f.number<=2) {
   unsigned bit=1u<<(f.number-1);
   if(f.wire!=1 || (mask&bit))return false;
   mask|=bit;if(f.number==1)s->low=f.value;else s->high=f.value;
  }
 }
 return mask==3 && (s->low || s->high);
}
struct rw_pb_event {uint32_t id;uint64_t ticks;const uint8_t *data;size_t n;};
static bool rw_pb_event(const uint8_t *p,size_t n,struct rw_pb_event *e) {
 struct rw_pb_cursor c={p,n};struct rw_pb_field f;unsigned mask=0;
 while(c.n) {
  if(!rw_pb_next(&c,&f))return false;
  if(f.number<=3) {
   unsigned bit=1u<<(f.number-1);if(mask&bit)return false;mask|=bit;
   if(f.number==1){if(f.wire!=5)return false;e->id=(uint32_t)f.value;}
   if(f.number==2){if(f.wire!=1)return false;e->ticks=f.value;}
   if(f.number==3){if(f.wire!=2)return false;e->data=f.data;e->n=f.length;}
  }
 }
 return mask==7;
}
bool rw_ssc_events(const uint8_t *p,size_t n,rw_ssc_event_fn cb,void *ctx) {
 if(!p || !n || n>65536 || !cb)return false;
 struct rw_pb_cursor c={p,n};struct rw_pb_field f;struct rw_ssc_suid s={0};
 unsigned ids=0,count=0;struct rw_pb_event e={0};
 /* Validate the complete batch before publishing any rw_pb_event; SUID may be last. */
 while(c.n) {
  if(!rw_pb_next(&c,&f))return false;
  if(f.number==1){if(ids++ || f.wire!=2 || !rw_pb_suid(f.data,f.length,&s))return false;}
  if(f.number==2){if(f.wire!=2 || ++count>64 || !rw_pb_event(f.data,f.length,&e))return false;}
 }
 if(ids!=1 || !count)return false;
 c=(struct rw_pb_cursor){p,n};
 while(c.n) {
  if(!rw_pb_next(&c,&f))return false;
  if(f.number==2) {if(!rw_pb_event(f.data,f.length,&e))return false;cb(ctx,&s,e.id,e.ticks,e.data,e.n);}
 }
 return true;
}
bool rw_ssc_vector(const uint8_t *p,size_t n,uint32_t bits[3],uint32_t *accuracy) {
 if(!p || !bits || !accuracy || n>256)return false;
 struct rw_pb_cursor c={p,n};struct rw_pb_field f;unsigned count=0,status=0;uint32_t values[3],a=0;
 while(c.n) {
  if(!rw_pb_next(&c,&f))return false;
  if(f.number==1) {
   if(f.wire==5){if(count>=3)return false;values[count++]=(uint32_t)f.value;}
   else if(f.wire==2) {
    if(f.length%4 || f.length/4>3-count)return false;
    for(size_t i=0;i<f.length;i+=4)values[count++]=(uint32_t)rw_pb_little(f.data+i,4);
   } else return false;
  } else if(f.number==2) {
   if(f.wire!=0 || status++ || f.value>3)return false;a=(uint32_t)f.value;
  }
 }
 if(count!=3 || status!=1)return false;
 for(unsigned i=0;i<3;i++)if((values[i]&0x7f800000u)==0x7f800000u)return false;
 memcpy(bits,values,sizeof(values));*accuracy=a;return true;
}
bool rw_ssc_find_suid(const uint8_t *p,size_t n,const char *type,struct rw_ssc_suid *s) {
 if(!p || !type || !s || n>4096)return false;
 struct rw_pb_cursor c={p,n};struct rw_pb_field f;unsigned names=0,ids=0;bool match=false;struct rw_ssc_suid chosen={0};
 while(c.n) {
  if(!rw_pb_next(&c,&f))return false;
  if(f.number==1){if(f.wire!=2 || names++)return false;match=strlen(type)==f.length && !memcmp(type,f.data,f.length);}
  if(f.number==2) {struct rw_ssc_suid found;if(f.wire!=2 || !rw_pb_suid(f.data,f.length,&found))return false;if(!ids++)chosen=found;}
 }
 if(!match || !ids)return false;*s=chosen;return true;
}
static void rw_pb_put(uint8_t *p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static size_t rw_pb_request(uint8_t *out,size_t cap,uint16_t tx,const struct rw_ssc_suid *s,
 uint32_t msg,const uint8_t *payload,size_t n) {
 if(!out || !tx || !s || n>32)return 0;
 size_t pb=20+5+6+4+n,total=16+pb;
 if(cap<total)return 0;
 out[0]=0;rw_pb_put(out+1,tx,2);rw_pb_put(out+3,0x20,2);rw_pb_put(out+5,total-7,2);
 out[7]=1;rw_pb_put(out+8,pb+2,2);rw_pb_put(out+10,pb,2);
 uint8_t *p=out+12;*p++=0x0a;*p++=18;*p++=9;rw_pb_put(p,s->low,8);p+=8;*p++=17;rw_pb_put(p,s->high,8);p+=8;
 *p++=0x15;rw_pb_put(p,msg,4);p+=4;
 *p++=0x1a;*p++=4;*p++=8;*p++=1;*p++=16;*p++=0;
 *p++=0x22;*p++=(uint8_t)(n+2);*p++=0x12;*p++=(uint8_t)n;memcpy(p,payload,n);
 p+=n;*p++=0x10;*p++=1;*p++=0;*p=1; /* Large reports (0x22). */
 return total;
}
size_t rw_ssc_lookup(uint8_t *out,size_t cap,uint16_t tx,const char *type) {
 if(!type || (strcmp(type,"accel") && strcmp(type,"gyro") && strcmp(type,"mag") && strcmp(type,"registry")))return 0;
 uint8_t b[16];size_t n=strlen(type);b[0]=10;b[1]=(uint8_t)n;memcpy(b+2,type,n);
 b[n+2]=16;b[n+3]=0;b[n+4]=24;b[n+5]=1;
 const struct rw_ssc_suid s={0xababababababababull,0xababababababababull};
 return rw_pb_request(out,cap,tx,&s,512,b,n+6);
}
size_t rw_ssc_stream(uint8_t *out,size_t cap,uint16_t tx,const struct rw_ssc_suid *s,uint32_t rate) {
 /* Bring-up profile deliberately limited to validated finite positive 20/50 Hz. */
 if(!s || !(s->low || s->high) || (rate!=0x41a00000 && rate!=0x42480000))return 0;
 uint8_t b[5]={13,0,0,0,0};rw_pb_put(b+1,rate,4);return rw_pb_request(out,cap,tx,s,513,b,5);
}

/* QMI service 400 framing, independently implemented from its public schema.
 * Ordinary reports only: request explicitly selects small-report mode.
 * Unknown TLVs are bounded/skipped; duplicate required TLVs fail closed. */
bool rw_ssc_unwrap(const void *packet,size_t n,struct rw_ssc_wire *out) {
 if(!packet || !out || n<7 || n>65536)return false;
 const uint8_t *p=packet;struct rw_ssc_wire w={0};
 w.flag=p[0];w.tx=(uint16_t)rw_pb_little(p+1,2);
 uint16_t msg=(uint16_t)rw_pb_little(p+3,2),body=(uint16_t)rw_pb_little(p+5,2);
 if((size_t)body!=n-7 || !((w.flag==2 && msg==0x20) || (w.flag==4 && (msg==0x21 || msg==0x22))))return false;
 unsigned have_result=0,have_payload=0,have_client=0;
 for(size_t off=7;off<n;) {
  if(n-off<3)return false;
  unsigned type=p[off];size_t len=(size_t)rw_pb_little(p+off+1,2);off+=3;
  if(len>n-off)return false;
  if(w.flag==2 && type==2) {
   if(have_result++ || len!=4)return false;
   w.result=(uint16_t)rw_pb_little(p+off,2);w.error=(uint16_t)rw_pb_little(p+off+2,2);
   if(w.result>1 || (!w.result && w.error))return false;
  } else if(w.flag==4 && type==1) {
   if(have_client++ || (len!=4 && len!=8))return false;
  } else if(w.flag==4 && type==2) {
   if(have_payload++ || len<2)return false;
   size_t inner=(size_t)rw_pb_little(p+off,2);
   if(inner!=len-2 || !inner)return false;
   w.payload=p+off+2;w.length=inner;
  }
  off+=len;
 }
 if(w.flag==2 ? have_result!=1 : (have_payload!=1 || have_client!=1))return false;
 *out=w;return true;
}
/* SPDX-License-Identifier: MIT */
#ifndef RW_SSC_CLIENT_H
#define RW_SSC_CLIENT_H
typedef int (*rw_ssc_send_fn)(void *,const void *,size_t);
typedef void (*rw_ssc_post_fn)(void *,unsigned,uint64_t,const uint32_t [3],uint32_t);
struct rw_ssc_client {
 rw_ssc_send_fn send;rw_ssc_post_fn post;void *ctx;
 struct rw_ssc_suid suid[3];
 bool known[3],pending[6],have_ticks[3],registry_ready;
 uint64_t ticks[3];
 unsigned samples[3],unreliable[3],responses,malformed,unknown_suid;
 unsigned unexpected_response,out_of_order,changed_suid,fatal;
};
/* Transport serializes calls, including synchronous callbacks from send().
 * Context and transport outlive the client. No lifecycle waits in callbacks. */
bool rw_ssc_client_start(struct rw_ssc_client *,rw_ssc_send_fn,rw_ssc_post_fn,void *);
bool rw_ssc_client_receive(struct rw_ssc_client *,const void *,size_t);
bool rw_ssc_client_complete(const struct rw_ssc_client *,unsigned minimum);
#endif
/* SPDX-License-Identifier: MIT */
static bool rw_client_equal(const struct rw_ssc_suid *a,const struct rw_ssc_suid *b) {
 return a->low==b->low && a->high==b->high;
}
static const char *const names[3]={"accel","gyro","mag"};
static bool rw_client_discover(struct rw_ssc_client *c) {
 for(unsigned i=0;i<3;i+=2) {
  uint8_t req[128];uint16_t tx=(uint16_t)(i==0?2:3);
  size_t n=rw_ssc_lookup(req,sizeof(req),tx,names[i]);
  c->pending[tx-1]=true;
  if(!n || c->send(c->ctx,req,n)){c->fatal=1;return false;}
  if(c->fatal)return false;
 }
 return true;
}
static void rw_client_event(void *arg,const struct rw_ssc_suid *uid,uint32_t id,uint64_t ticks,const uint8_t *p,size_t n) {
 struct rw_ssc_client *c=arg;
 if(c->fatal)return;
 const struct rw_ssc_suid lookup={0xababababababababull,0xababababababababull};
 if(rw_client_equal(uid,&lookup) && id==768) {
  if(!c->registry_ready) {
   struct rw_ssc_suid found;
   if(rw_ssc_find_suid(p,n,"registry",&found)) {
    c->registry_ready=true;
    rw_client_discover(c);
   }
   return;
  }
  for(unsigned i=0;i<3;i+=2) {
   struct rw_ssc_suid found;
   if(!rw_ssc_find_suid(p,n,names[i],&found))continue;
   if(c->known[i]) {
    if(!rw_client_equal(&c->suid[i],&found))c->changed_suid++;
    return; /* Existing streams are never silently retargeted. */
   }
   c->suid[i]=found;c->known[i]=true;
   uint8_t req[128];uint16_t tx=(uint16_t)(i+4);
   size_t bytes=rw_ssc_stream(req,sizeof(req),tx,&found,0x41a00000u);
   c->pending[tx-1]=true;
   if(!bytes || c->send(c->ctx,req,bytes)) {c->fatal=1;return;}
  }
  return;
 }
 if(id!=1025)return;
 for(unsigned i=0;i<3;i+=2) {
  if(!c->known[i] || !rw_client_equal(uid,&c->suid[i]))continue;
  uint32_t bits[3],accuracy;
  if(!rw_ssc_vector(p,n,bits,&accuracy)){c->malformed++;return;}
  if(!accuracy){c->unreliable[i]++;return;}
  if(c->have_ticks[i] && ticks<=c->ticks[i]){c->out_of_order++;return;}
  c->ticks[i]=ticks;c->have_ticks[i]=true;c->samples[i]++;
  c->post(c->ctx,i+1,ticks,bits,accuracy);
  return;
 }
 c->unknown_suid++;
}
bool rw_ssc_client_start(struct rw_ssc_client *c,rw_ssc_send_fn send,rw_ssc_post_fn post,void *ctx) {
 if(!c || !send || !post)return false;
 memset(c,0,sizeof(*c));c->send=send;c->post=post;c->ctx=ctx;
 uint8_t req[128];size_t n=rw_ssc_lookup(req,sizeof(req),1,"registry");
 c->pending[0]=true;
 if(!n || send(ctx,req,n)){c->fatal=1;return false;}
 if(c->fatal)return false; /* send may synchronously deliver a response */
 return true;
}
bool rw_ssc_client_receive(struct rw_ssc_client *c,const void *packet,size_t n) {
 if(!c || !c->send || c->fatal)return false;
 struct rw_ssc_wire w;
 if(!rw_ssc_unwrap(packet,n,&w)){c->malformed++;return false;}
 if(w.flag==2) {
  if(w.tx<1 || w.tx>6 || !c->pending[w.tx-1]){c->unexpected_response++;return false;}
  c->pending[w.tx-1]=false;c->responses++;
  if(w.result || w.error){c->fatal=w.error?w.error:1;return false;}
  return true;
 }
 if(!rw_ssc_events(w.payload,w.length,rw_client_event,c)){c->malformed++;return false;}
 return !c->fatal;
}
bool rw_ssc_client_complete(const struct rw_ssc_client *c,unsigned minimum) {
 if(!c || c->fatal || !minimum)return false;
 for(unsigned i=0;i<6;i++)if(c->pending[i])return false;
 for(unsigned i=0;i<3;i+=2)if(!c->known[i] || c->samples[i]<minimum)return false;
 return true;
}
/* SPDX-License-Identifier: MIT */
#include <kern/clock.h>
#include <kern/locks.h>
#include <miscfs/devfs/devfs.h>
#include <sys/conf.h>
#include <sys/errno.h>
#include <sys/proc.h>
#include <sys/systm.h>
/* Header and integer-only protocol implementation are inserted before this. */
static LCK_GRP_DECLARE(mi8_motion_group,"mi8-motion");
static LCK_MTX_DECLARE(mi8_motion_lock,&mi8_motion_group);
static struct rw_motion_state mi8_motion_state={
 .version=RW_MOTION_VERSION,.size=sizeof(struct rw_motion_state)
};
static void mi8_motion_reset(void) {
 lck_mtx_lock(&mi8_motion_lock);
 mi8_motion_state.available_mask=0;
 lck_mtx_unlock(&mi8_motion_lock);
}
static void mi8_motion_post(unsigned kind,uint64_t ticks,const uint32_t bits[3],uint32_t accuracy) {
 if(kind<1 || kind>3 || accuracy<1 || accuracy>3)return;
 for(unsigned i=0;i<3;i++)if((bits[i]&0x7f800000u)==0x7f800000u)return;
 uint64_t ns;absolutetime_to_nanoseconds(mach_absolute_time(),&ns);
 lck_mtx_lock(&mi8_motion_lock);
 struct rw_motion_sample *s=&mi8_motion_state.samples[kind-1];
 s->version=1;s->size=sizeof(*s);s->kind=kind;s->accuracy=accuracy;
 s->time_ns=ns;s->source_ticks=ticks;s->seq++;
 memcpy(s->value_bits,bits,12);
 /* Axes and magnetic calibration are not yet verified on this physical unit. */
 s->flags=0;mi8_motion_state.available_mask|=1u<<(kind-1);
 lck_mtx_unlock(&mi8_motion_lock);
}
static int mi8_motion_open(__unused dev_t d,__unused int f,__unused int t,__unused struct proc *p){return 0;}
static int mi8_motion_ioctl(__unused dev_t d,u_long cmd,caddr_t data,__unused int f,__unused struct proc *p) {
 if(cmd!=RW_MOTION_GET_STATE)return ENOTTY;
 lck_mtx_lock(&mi8_motion_lock);
 memcpy(data,&mi8_motion_state,sizeof(mi8_motion_state));
 lck_mtx_unlock(&mi8_motion_lock);return 0;
}
static const struct cdevsw mi8_motion_cdev={
 .d_open=mi8_motion_open,.d_close=mi8_motion_open,.d_read=eno_rdwrt,.d_write=eno_rdwrt,
 .d_ioctl=mi8_motion_ioctl,.d_stop=eno_stop,.d_reset=eno_reset,.d_select=eno_select,
 .d_mmap=eno_mmap,.d_strategy=eno_strat,.d_type=0
};
static bool mi8_motion_device_init(void) {
 int major=cdevsw_add(-1,&mi8_motion_cdev);
 if(major<0 || !devfs_make_node(makedev(major,0),DEVFS_CHAR,UID_ROOT,GID_WHEEL,0444,"redwood-motion")) {
  say("mi8motion: device creation failed\n");return false;
 }
 return true;
}
#define MI8_SLPI_PHYS 0x96b00000u
#define MI8_SLPI_BYTES 0x01400000u
#define MI8_SLPI_HOST 3u
#define MI8_MDT_RELOCATABLE (1u << 27)

#define MI8_SLPI_PAS 12u

static bool
mi8_slpi_scm(const char *operation, uint32_t command, uint32_t args,
    uint64_t first, uint64_t second)
{
	uint64_t answer = ~0ull;
	int32_t result = scm(operation, command, args, MI8_SLPI_PAS, first, second, 0, &answer);

	say("mi8motion: %s: scm=%d pas=%#llx\n", operation, result, answer);
	return result == 0 && answer == 0;
}

static bool
mi8_slpi_copy(uint32_t image_base, const uint8_t *mdt)
{
	const uint32_t chunk_size = 64 * 1024;
	uint32_t count = mdt[44] | mdt[45] << 8;
	uint8_t *buffer = kalloc_data(chunk_size, Z_WAITOK);
	vm_offset_t map = ml_io_map_unmappable(MI8_SLPI_PHYS, MI8_SLPI_BYTES, VM_WIMG_WCOMB);
	bool ok = false;

	if (!buffer || !map) {
		goto out;
	}
	for (uint32_t i = 0; i < count; i++) {
		struct elf_phdr ph;
		struct fs_file file;
		char path[32];

		memcpy(&ph, mdt + 52 + i * sizeof(ph), sizeof(ph));
		if (ph.type != 1 || MDT_HASH(ph.flags) || !ph.memory_size) {
			continue;
		}
		if (ph.paddr < image_base || ((ph.paddr - image_base) & 7) ||
		    (uint64_t)(ph.paddr - image_base) + (((uint64_t)ph.memory_size + 7) & ~7ull) > MI8_SLPI_BYTES) {
			goto out;
		}
		snprintf(path, sizeof(path), "image/slpi_dp.b%02u", i);
		if (ph.file_size && (!fs_lookup(path, &file) || file.dir || file.size != ph.file_size)) {
			goto out;
		}
		volatile uint64_t *dst = (volatile uint64_t *)(map + ph.paddr - image_base);
		for (uint32_t offset = 0; offset < ph.memory_size; offset += chunk_size) {
			uint32_t length = MIN(chunk_size, ph.memory_size - offset);
			uint32_t content = offset < ph.file_size ? MIN(ph.file_size - offset, length) : 0;
			if (content && fs_file_read(&file, offset, buffer, content) != 0) {
				say("mi8motion: SLPI split file read error at segment %u offset %#x\n", i, offset);
				goto out;
			}
			uint32_t rounded = (length + 7) & ~7u;
			bzero(buffer + content, rounded - content);
			for (uint32_t n = 0; n < rounded; n += 8) {
				uint64_t word;
				memcpy(&word, buffer + n, sizeof(word));
				dst[(offset + n) / 8] = word;
			}
		}
	}
	settle();
	ok = true;
out:
	if (map) {
		ml_io_unmap(map, MI8_SLPI_BYTES);
	}
	if (buffer) {
		kfree_data(buffer, chunk_size);
	}
	return ok;
}

static bool
mi8_slpi_smem_prepare(struct mi8_remote *remote)
{
	static const char *const names[] = { "master-kernel" };
	static const struct { uint32_t id, size; } items[] = { { 478, 32 }, { 479, 16384 } };
	uint32_t line = 0, span = 0, size = 0;
	uint32_t partition = smem_partition(SMEM_US, remote->remote, &line, &span);

	if (!partition || remote_item(remote, 481, &size) || remote_item(remote, 480, &size)) {
		return false;
	}
	make_our_item(remote->remote, 430, names, 1);
	remote->our_item = remote_item(remote, 430, &size);
	if (!remote->our_item || size < sizeof(struct smp2p) || !lock_take()) {
		return false;
	}
	bool ok = true;
	for (unsigned i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
		if (item_find(partition, line, items[i].id, &size) ||
		    !item_make_locked(partition, items[i].id, items[i].size)) {
			ok = false;
			break;
		}
		uint32_t at = item_find(partition, line, items[i].id, &size);
		if (!at || size != items[i].size) {
			ok = false;
			break;
		}
		for (uint32_t n = 0; n < size; n += 4) {
			smem_poke(at + n, 0);
		}
	}
	settle();
	lock_give();
	return ok;
}

static void
mi8_slpi_glink_ring(__unused void *arg)
{
	ring(1u << 24);
}

struct mi8_host_listener;
static struct mi8_host_listener *slpi_listener;
static void mi8_listener_pump(struct mi8_glink *);
static void mi8_listener_destroy(void);
static bool mi8_listener_error(void);

struct mi8_ssc_link {
	const struct redwood_qrtr_ops *ops;
	struct redwood_qrtr_port *handle;
	uint32_t node, port;
	struct rw_ssc_client client;
};

static int
mi8_ssc_send(void *opaque, const void *data, size_t length)
{
	struct mi8_ssc_link *ssc = opaque;
	return ssc->ops->send(ssc->handle, ssc->node, ssc->port, data, length);
}

static void
mi8_ssc_post(__unused void *opaque, unsigned kind, uint64_t ticks,
    const uint32_t bits[3], uint32_t accuracy)
{
	mi8_motion_post(kind, ticks, bits, accuracy);
}

static void
mi8_ssc_receive(void *opaque, uint32_t node, uint32_t port, const void *data, size_t size)
{
	struct mi8_ssc_link *ssc = opaque;
	if (node == ssc->node && port == ssc->port) {
		rw_ssc_client_receive(&ssc->client, data, size);
	}
}

static void
mi8_suid_discover(struct mi8_glink *link, struct mi8_remote *remote,
    const struct mi8_qrtr_server *server)
{
	struct mi8_ssc_link ssc = {
		.ops = mi8_glink_qrtr_ops(link), .node = server->node, .port = server->port,
	};
	ssc.handle = ssc.ops->open(mi8_ssc_receive, NULL, &ssc);
	if (!ssc.handle) {
		say("mi8sns: cannot open SSC client\n");
		return;
	}
	if (rw_ssc_client_start(&ssc.client, mi8_ssc_send, mi8_ssc_post, &ssc)) {
		uint64_t until = now_us() + 95000000;
		uint64_t next_report = now_us() + 2000000;
 uint64_t next_registry = now_us() + 1000000;
 bool registry_logged = false;
		while (!mi8_slpi_stopping() && audio_alive(remote) && !ssc.client.fatal) {
			mi8_glink_poll_once(link);
            mi8_listener_pump(link);
            if (mi8_listener_error()) break;
 if (!ssc.client.registry_ready && !ssc.client.pending[0] && now_us() >= next_registry) {
  uint8_t req[128];
  size_t bytes = rw_ssc_lookup(req, sizeof(req), 1, "registry");
  ssc.client.pending[0] = true;
  if (!bytes || ssc.client.send(ssc.client.ctx, req, bytes)) {
   ssc.client.fatal = 1;
  }
  next_registry = now_us() + 1000000;
 }
 if (ssc.client.registry_ready && !registry_logged) {
  say("mi8sns: registry SUID ready\n");
  registry_logged = true;
 }
			if (now_us() >= next_report) {
				say("mi8sns: accel=%u mag=%u samples=%u/%u responses=%u malformed=%u\n",
				    ssc.client.known[0], ssc.client.known[2], ssc.client.samples[0],
				    ssc.client.samples[2], ssc.client.responses, ssc.client.malformed);
				if (now_us() > until &&
				    (!ssc.client.known[0] || !ssc.client.known[2])) {
					say("mi8sns: SSC sensor SUID timeout\n");
					break;
				}
				next_report = now_us() + 12000000;
			}
			delay_for_interval(2, NSEC_PER_MSEC);
		}
	}
	ssc.ops->close(ssc.handle);
	say("mi8sns: stopped accel=%u mag=%u responses=%u malformed=%u fatal=%u\n",
	    ssc.client.samples[0], ssc.client.samples[2], ssc.client.responses,
	    ssc.client.malformed, ssc.client.fatal);
}

static int
mi8_slpi_publish(void *context, struct redwood_qrtr_port *port, uint32_t service,
    uint32_t version, uint32_t instance)
{
	return mi8_glink_qrtr_publish(context, port, service, version, instance);
}

static struct mi8_hostsvc *
mi8_slpi_domains(struct mi8_glink *link)
{
	/* The paths and instance are from this device's slpir.jsn and slpius.jsn. */
	static const char *const services[] = { "tms/servreg" };
	static const struct mi8_pd_domain domains[] = {
		{ "msm/slpi/root_pd", 90, services, 1 },
		{ "msm/slpi/sensor_pd", 90, services, 1 },
	};
	const struct mi8_hostsvc_cfg config = {
		.qrtr = mi8_glink_qrtr_ops(link), .publish = mi8_slpi_publish,
		.domains = domains, .n_domains = 2, .log = svc_log,
		.ctx = link, .pdm_only = true,
	};
	return mi8_hostsvc_create(&config);
}

#ifndef MI8_SLPI_ATTACH_H
#define MI8_SLPI_ATTACH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MI8_SLPI_ATTACH_MESSAGE_SIZE 40u
#define MI8_SLPI_RPC_PAGE_SIZE 4096u

/* Buffer must be a shared page already owned by this session. page_address is
 * its DSP-visible physical address; this helper does not assign DMA memory.
 */
bool mi8_slpi_attach_encode(uint8_t *message, size_t message_size, void *page,
    size_t page_size, uint64_t page_address, uint32_t client, uint8_t sequence);

/* Return false for unrelated or malformed replies. Keep the page alive until
 * the matching reply arrives or until the DSP is stopped and DMA revoked. */
bool mi8_slpi_attach_decode(const void *data, size_t size, uint8_t sequence, int32_t *status);

#endif
#ifndef MI8_SLPI_SESSION_H
#define MI8_SLPI_SESSION_H


struct mi8_glink;

enum mi8_slpi_attach_state {
	MI8_SLPI_IDLE,
	MI8_SLPI_WAITING,
	MI8_SLPI_REPLIED,
};

struct mi8_slpi_session {
	enum mi8_slpi_attach_state state;
	uint8_t sequence;
	int32_t remote_status;
};

/* The owner serializes begin, polling, and status reads on one worker. GLINK
 * may call receive synchronously during begin. The owner must retain the
 * DMA page while state is WAITING, including on transport errors. */
int mi8_slpi_session_begin(struct mi8_slpi_session *, struct mi8_glink *,
    void *shared_page, size_t page_size, uint64_t page_address, uint32_t client,
    uint8_t sequence, void (*sync_page)(void *, size_t));

/* Install as the raw GLINK channel callback with the session as context. */
void mi8_slpi_session_receive(void *, const void *, size_t);

#endif

#ifdef KERNEL
#include <libkern/libkern.h>
#else
#include <string.h>
#endif

enum {
	SENSORS_PD = 2,
	INIT_HANDLE = 1,
	ATTACH_SCALARS = 1 << 16,
	/* One remote arg, one invoke buffer and one physical page descriptor,
	 * followed by 16 64-bit file descriptors and 64 32-bit CRCs, aligned to 128. */
	CLIENT_OFFSET = 512,
};

static void
put_le(uint8_t *bytes, uint64_t value, size_t width)
{
	for (size_t index = 0; index < width; index++) {
		bytes[index] = (uint8_t)value;
		value >>= 8;
	}
}

static uint64_t
read_le(const uint8_t *bytes, size_t width)
{
	uint64_t value = 0;
	while (width) {
		value = value << 8 | bytes[--width];
	}
	return value;
}

bool
mi8_slpi_attach_encode(uint8_t *message, size_t message_size, void *buffer,
    size_t page_size, uint64_t page_address, uint32_t client, uint8_t sequence)
{
	if (!message || message_size != MI8_SLPI_ATTACH_MESSAGE_SIZE || !buffer ||
	    page_size < MI8_SLPI_RPC_PAGE_SIZE || !page_address || (page_address & (MI8_SLPI_RPC_PAGE_SIZE - 1)) ||
	    page_address > UINT32_MAX - (MI8_SLPI_RPC_PAGE_SIZE - 1) || !client || client > INT32_MAX || !sequence) {
		return false;
	}
	uint8_t *page = buffer;
	memset(page, 0, MI8_SLPI_RPC_PAGE_SIZE);
	/* Remote argument pointer contributes its offset within the page. Use
	 * the same offset in the shared physical region and omit host VA bits. */
	put_le(page, page_address + CLIENT_OFFSET, 8);
	put_le(page + 8, sizeof(client), 8);
	put_le(page + 16, 1, 4);
	put_le(page + 24, page_address, 8);
	put_le(page + 32, MI8_SLPI_RPC_PAGE_SIZE, 8);
	put_le(page + CLIENT_OFFSET, client, sizeof(client));

	memset(message, 0, message_size);
	put_le(message + 4, client, 4);
	put_le(message + 8, ((uint64_t)sequence << 4) | SENSORS_PD, 8);
	put_le(message + 16, INIT_HANDLE, 4);
	put_le(message + 20, ATTACH_SCALARS, 4);
	put_le(message + 24, page_address, 8);
	put_le(message + 32, MI8_SLPI_RPC_PAGE_SIZE, 8);
	return true;
}

bool
mi8_slpi_attach_decode(const void *data, size_t size, uint8_t sequence, int32_t *status)
{
	if (!data || !status || !sequence || (size != 12 && size != 16)) {
		return false;
	}
	const uint8_t *reply = data;
	uint64_t context = read_le(reply, 8);
	if ((context >> 4) != sequence || ((context & 15u) && (context & 15u) != SENSORS_PD)) {
		return false;
	}
	uint32_t result = (uint32_t)read_le(reply + 8, 4);
	*status = result <= INT32_MAX ? (int32_t)result : -1 - (int32_t)(UINT32_MAX - result);
	return true;
}

#ifdef KERNEL
#include <sys/errno.h>
#else
#include <errno.h>
#endif

int
mi8_slpi_session_begin(struct mi8_slpi_session *session, struct mi8_glink *link,
    void *page, size_t page_size, uint64_t page_address, uint32_t client,
    uint8_t sequence, void (*sync_page)(void *, size_t))
{
	if (!session || !link || !sync_page) return EINVAL;
	if (session->state != MI8_SLPI_IDLE) return EALREADY;
	struct mi8_glink_channel_status link_status;
	int error = mi8_glink_raw_status(link, &link_status);
	if (error) return error;
	uint8_t message[MI8_SLPI_ATTACH_MESSAGE_SIZE];
	if (!mi8_slpi_attach_encode(message, sizeof(message), page, page_size, page_address, client, sequence)) {
		return EINVAL;
	}
	sync_page(page, MI8_SLPI_RPC_PAGE_SIZE);
	session->sequence = sequence;
	session->state = MI8_SLPI_WAITING;
	return mi8_glink_raw_send(link, message, sizeof(message), 1000);
}

void
mi8_slpi_session_receive(void *context, const void *bytes, size_t size)
{
	struct mi8_slpi_session *session = context;
	if (session->state == MI8_SLPI_WAITING &&
	    mi8_slpi_attach_decode(bytes, size, session->sequence, &session->remote_status)) {
		session->state = MI8_SLPI_REPLIED;
	}
}
static vm_offset_t slpi_rpc_page;
static uint32_t slpi_rpc_phys;
static uint64_t slpi_rpc_owners = 1ull << VMID_HLOS;

static void
mi8_slpi_sync_page(void *page, size_t size)
{
	vm_offset_t start = (vm_offset_t)page;
	for (vm_offset_t line = start; line < start + size; line += 64) {
		__asm__ volatile ("dc civac, %0" : : "r" (line) : "memory");
	}
	settle();
}

static bool
mi8_slpi_rpc_assign(uint64_t owners)
{
	if (adsp_shared_serial) lck_mtx_lock(&remote_shared_lock);
	bool ok = assign_owners("SLPI FastRPC page", slpi_rpc_phys, PAGE_SIZE, &slpi_rpc_owners, owners);
	if (adsp_shared_serial) lck_mtx_unlock(&remote_shared_lock);
	return ok;
}

static void
mi8_slpi_probe_attach(struct mi8_glink *link, struct mi8_slpi_session *session,
    struct mi8_remote *remote)
{
	if (slpi_rpc_page || kmem_alloc_contig(kernel_map, &slpi_rpc_page, PAGE_SIZE,
	    PAGE_MASK, (ppnum_t)(UINT32_MAX >> PAGE_SHIFT), 0,
	    KMA_KOBJECT | KMA_ZERO | KMA_DATA, VM_KERN_MEMORY_IOKIT) != KERN_SUCCESS) {
		say("mi8sns: FastRPC could not allocate a dedicated page\n");
		return;
	}
	uint64_t physical = kvtophys(slpi_rpc_page);
	if (!physical || physical > UINT32_MAX - (PAGE_SIZE - 1) || (physical & (PAGE_SIZE - 1))) {
		kmem_free(kernel_map, slpi_rpc_page, PAGE_SIZE);
		slpi_rpc_page = 0;
		say("mi8sns: FastRPC dedicated page is outside the firmware address range\n");
		return;
	}
	slpi_rpc_phys = (uint32_t)physical;
	/* Qualcomm VMID 5 is the SSC DSP. Scope the grant to the owned page. */
	if (!mi8_slpi_rpc_assign((1ull << VMID_HLOS) | (1ull << 5))) {
		kmem_free(kernel_map, slpi_rpc_page, PAGE_SIZE);
		slpi_rpc_page = 0;
		return;
	}
	int error = mi8_slpi_session_begin(session, link, (void *)slpi_rpc_page, PAGE_SIZE,
	    slpi_rpc_phys, 0x5244, 1, mi8_slpi_sync_page);
	uint64_t deadline = now_us() + 3000000;
	while (!mi8_slpi_stopping() && session->state == MI8_SLPI_WAITING && now_us() < deadline && audio_alive(remote)) {
		mi8_glink_poll_once(link);
		delay_for_interval(2, NSEC_PER_MSEC);
	}
	say("mi8sns: FastRPC sensors PD attach transport=%d state=%u response=%d\n",
	    error, (unsigned)session->state, session->remote_status);
}

struct mi8_slpi_rpc_buffer {
	void *data;
	size_t bytes;
};

static int
mi8_slpi_rpc_call(struct mi8_glink *link, struct mi8_remote *remote,
    struct mi8_slpi_session *session, uint32_t handle, unsigned method,
    unsigned inputs, unsigned outputs, const struct mi8_slpi_rpc_buffer *buffers,
    uint32_t timeout_ms)
{
	unsigned count = inputs + outputs;
	uint8_t *page = (uint8_t *)slpi_rpc_page;
	uint8_t message[40] = {0};
	uint32_t offsets[4] = {0};
	uint32_t position = 640;

	if (!page || count > 4 || session->state == MI8_SLPI_WAITING || mi8_slpi_stopping()) {
		return EINVAL;
	}
	bzero(page, 4096);
	for (unsigned i = 0; i < count; i++) {
		size_t length = buffers[i].bytes;
		if (!length) {
			continue;
		}
		if (!buffers[i].data || length > 4096 - position) {
			return EMSGSIZE;
		}
		offsets[i] = position;
		put_le(page + 16 * i, slpi_rpc_phys + position, 8);
		put_le(page + 16 * i + 8, length, 8);
		put_le(page + 16 * count + 8 * i, 1, 4);
		put_le(page + 16 * count + 8 * i + 4, i, 4);
		put_le(page + 24 * count + 16 * i, slpi_rpc_phys, 8);
		put_le(page + 24 * count + 16 * i + 8, 4096, 8);
		if (i < inputs) {
			memcpy(page + position, buffers[i].data, length);
		}
		position = (position + (uint32_t)length + 127) & ~127u;
	}
	const uint32_t client = 0x5244;
	session->sequence++;
	session->state = MI8_SLPI_WAITING;
	put_le(message, client, 4);
	put_le(message + 4, client + 1, 4);
	put_le(message + 8, ((uint64_t)session->sequence << 4) | 2, 8);
	put_le(message + 16, handle, 4);
	put_le(message + 20, (method << 24) | (inputs << 16) | (outputs << 8), 4);
	put_le(message + 24, count ? slpi_rpc_phys : 0, 8);
	put_le(message + 32, count ? 4096 : 0, 8);
	mi8_slpi_sync_page(page, 4096);
	int error = mi8_glink_raw_send(link, message, sizeof(message), 1000);
	uint64_t deadline = now_us() + timeout_ms * 1000ull;
	while (!error && !mi8_slpi_stopping() && session->state == MI8_SLPI_WAITING &&
	    now_us() < deadline && audio_alive(remote)) {
		mi8_glink_poll_once(link);
		delay_for_interval(2, NSEC_PER_MSEC);
	}
	if (error) {
		return error;
	}
	if (session->state != MI8_SLPI_REPLIED) {
		return ETIMEDOUT;
	}
	if (session->remote_status) {
		return EIO;
	}
	mi8_slpi_sync_page(page, 4096);
	for (unsigned i = inputs; i < count; i++) {
		if (offsets[i]) {
			memcpy(buffers[i].data, page + offsets[i], buffers[i].bytes);
		}
	}
	return 0;
}

/* SPDX-License-Identifier: MIT */
/* Single owner: the SLPI worker polls this state and QRTR on the same GLINK. */
struct mi8_host_listener {
 struct mi8_hrpc_host host;
 struct mi8_slpi_session *session;
 uint32_t next_in[4],next_out[4],offsets[4],logged_methods;
 uint8_t request[4096],reply[6144];
 size_t reply_bytes;
 bool pending,failed;
};
static int
mi8_listener_begin(struct mi8_glink *link,struct mi8_host_listener *l)
{
 struct mi8_slpi_session *s=l->session;
 uint8_t *page=(uint8_t *)slpi_rpc_page,message[40]={0};
 size_t lengths[4]={sizeof(l->next_in),l->reply_bytes,sizeof(l->next_out),sizeof(l->request)};
 void *data[4]={l->next_in,l->reply,l->next_out,l->request};
 uint32_t at=640;
 if(!page || PAGE_SIZE<16384 || s->state==MI8_SLPI_WAITING)return EBUSY;
 bzero(page,PAGE_SIZE);
 for(unsigned i=0;i<4;i++) {
  l->offsets[i]=0;
  if(!lengths[i])continue;
  if(at>PAGE_SIZE || lengths[i]>PAGE_SIZE-at)return EMSGSIZE;
  l->offsets[i]=at;
  put_le(page+16*i,slpi_rpc_phys+at,8);put_le(page+16*i+8,lengths[i],8);
  put_le(page+64+8*i,1,4);put_le(page+64+8*i+4,i,4);
  put_le(page+96+16*i,slpi_rpc_phys,8);put_le(page+104+16*i,PAGE_SIZE,8);
  if(i<2)memcpy(page+at,data[i],lengths[i]);
  at=(at+(uint32_t)lengths[i]+127)&~127u;
 }
 if(++s->sequence==0)s->sequence=1;
 s->state=MI8_SLPI_WAITING;
 put_le(message,0x5244,4);put_le(message+4,0x5245,4);
 put_le(message+8,((uint64_t)s->sequence<<4)|2,8);
 put_le(message+16,3,4);put_le(message+20,0x04020200,4);
 put_le(message+24,slpi_rpc_phys,8);put_le(message+32,PAGE_SIZE,8);
 mi8_slpi_sync_page(page,PAGE_SIZE);
 l->pending=true;
 /* On send failure, the DMA page remains owned until DSP shutdown. */
 return mi8_glink_raw_send(link,message,sizeof(message),1000);
}
static void
mi8_listener_pump(struct mi8_glink *link)
{
 struct mi8_host_listener *l=slpi_listener;
 if(!l || l->failed || mi8_slpi_stopping())return;
 if(l->pending) {
  if(l->session->state!=MI8_SLPI_REPLIED)return;
  if(l->session->remote_status) {
   say("mi8sns: hostrpc next2 remote error=%d\n",l->session->remote_status);
   l->failed=true;return;
  }
  mi8_slpi_sync_page((void *)slpi_rpc_page,PAGE_SIZE);
  memcpy(l->next_out,(uint8_t *)slpi_rpc_page+l->offsets[2],sizeof(l->next_out));
  memcpy(l->request,(uint8_t *)slpi_rpc_page+l->offsets[3],sizeof(l->request));
  l->pending=false;
  uint32_t bytes=l->next_out[3],code=14;
  l->reply_bytes=0;
  if(bytes<=sizeof(l->request)) {
   code=mi8_hrpc_dispatch(&l->host,l->next_out[1],l->next_out[2],l->request,bytes,
       l->reply,sizeof(l->reply),&l->reply_bytes);
  }
  say("mi8sns: hostrpc request=%u ctx=%u handle=%u scalars=%#x bytes=%u result=%u reply=%lu path=%s\n",
      l->host.requests,l->next_out[0],l->next_out[1],l->next_out[2],bytes,code,
      (unsigned long)l->reply_bytes,l->host.last_path);
  unsigned method=(l->next_out[2]>>24)&31;
  bool first_method=!(l->logged_methods&(1u<<method));
  l->logged_methods|=1u<<method;
  if(first_method || l->host.requests<=4 || (code && l->host.requests<=16)) {
   unsigned limit=bytes<128?bytes:128;if(limit>sizeof(l->request))limit=sizeof(l->request);
   for(unsigned i=0;i<limit;i+=16) {
    char hex[49];unsigned end=limit-i<16?limit-i:16;
    for(unsigned j=0;j<end;j++)snprintf(hex+3*j,4,"%02x ",l->request[i+j]);
    hex[3*end]=0;say("mi8sns: hostrpc input[%u]=%s\n",i,hex);
   }
  }
  l->next_in[0]=l->next_out[0];l->next_in[1]=code;
  l->next_in[2]=(uint32_t)l->reply_bytes;
 }
 int err=mi8_listener_begin(link,l);
 if(err) {say("mi8sns: hostrpc send error=%d\n",err);l->failed=true;}
}
static void
mi8_listener_destroy(void)
{
 /* redwood_image_file returns borrowed image/kept-cache storage. */
 if(slpi_listener) {kfree_data(slpi_listener,sizeof(*slpi_listener));slpi_listener=NULL;}
}
static void
mi8_slpi_listener_probe(struct mi8_glink *link,struct mi8_remote *remote,
 struct mi8_slpi_session *session)
{
 extern const uint8_t *redwood_image_file(const char *,const char *,uint64_t *,int *);
 uint64_t archive_bytes=0;
 const uint8_t *archive=redwood_image_file("fw","ssc-host-files.bin",&archive_bytes,NULL);
 if(!archive || archive_bytes>MI8_HRPC_MAX_ARCHIVE) {
  say("mi8sns: hostrpc archive unavailable bytes=%llu\n",(unsigned long long)archive_bytes);return;
 }
 struct mi8_host_listener *l=kalloc_data(sizeof(*l),Z_WAITOK|Z_ZERO);
 if(!l || !mi8_hrpc_init(&l->host,archive,(size_t)archive_bytes)) {
  if(l)kfree_data(l,sizeof(*l));
  say("mi8sns: hostrpc invalid archive\n");return;
 }
 char name[]="adsp_default_listener",error_text[128];
 uint32_t open_in[]={sizeof(name),sizeof(error_text)},open_out[2]={0};
 const struct mi8_slpi_rpc_buffer b[]={
  {open_in,sizeof(open_in)},{name,sizeof(name)},{open_out,sizeof(open_out)},{error_text,sizeof(error_text)}
 };
 int status=mi8_slpi_rpc_call(link,remote,session,0,0,2,2,b,3000);
 say("mi8sns: FastRPC listener open code=%d remote=%d handle=%u loader_error=%u\n",
     status,session->remote_status,open_out[0],open_out[1]);
 if(!status && open_out[0]>=4 && !open_out[1]) {
  status=mi8_slpi_rpc_call(link,remote,session,open_out[0],0,0,0,NULL,3000);
  say("mi8sns: FastRPC listener registration code=%d remote=%d\n",status,session->remote_status);
 } else status=EIO;
 if(!status) {
  status=mi8_slpi_rpc_call(link,remote,session,3,3,0,0,NULL,3000);
  say("mi8sns: FastRPC listener init2 code=%d remote=%d\n",status,session->remote_status);
 }
 if(status) {kfree_data(l,sizeof(*l));return;}
 l->session=session;l->next_in[1]=UINT32_MAX;l->next_in[3]=sizeof(l->request);
 slpi_listener=l;
 say("mi8sns: hostrpc continuous listener ready files=%u\n",l->host.file_count);
 mi8_listener_pump(link);
}
static bool mi8_listener_error(void) { return !slpi_listener || slpi_listener->failed; }

static void
mi8_slpi_qrtr(struct mi8_remote *remote)
{
	static const uint32_t intents[] = { 128, 128, 512, 1024 };
	struct mi8_slpi_session attach = {0};
	uint32_t rpc_probe = 0;
	PE_parse_boot_argn("mi8_slpi_rpc_probe", &rpc_probe, sizeof(rpc_probe));
	struct mi8_glink_cfg cfg = {
		.name = "dsps", .remote_pid = MI8_SLPI_HOST, .ctx = remote,
		.smem_item = audio_item, .smem_read = svc_read, .smem_write32 = svc_write32,
		.ring = mi8_slpi_glink_ring, .sleep_us = svc_sleep_us, .now_us = svc_now_us,
		.log = svc_log,
	};
	if (rpc_probe == 1) {
		cfg.auxiliary = (struct mi8_glink_raw_cfg) {
			.name = "fastrpcglink-apps-dsp", .local_cid = 2,
			.intent_sizes = intents, .intent_count = sizeof(intents) / sizeof(intents[0]),
			.receive = mi8_slpi_session_receive, .ctx = &attach,
		};
	}
	struct mi8_glink *link = mi8_glink_create(&cfg);
	if (!link) {
		say("mi8motion: GLINK allocation failed\n");
		return;
	}
	struct mi8_hostsvc *domains = mi8_slpi_domains(link);
	int status = mi8_glink_start(link);
	say("mi8motion: SLPI GLINK start returned %d\n", status);
	if (!status) {
		int domain_status = domains ? mi8_hostsvc_start(domains) : ENOMEM;
		say("mi8sns: SLPI domain mapper start status=%d\n", domain_status);
		uint64_t until = now_us() + 12000000;
		while (!mi8_slpi_stopping() && now_us() < until && audio_alive(remote)) {
			mi8_glink_poll_once(link);
			delay_for_interval(2, NSEC_PER_MSEC);
		}
		if (rpc_probe == 1 && !mi8_slpi_stopping()) {
			struct mi8_glink_channel_status raw = {0};
			int err = mi8_glink_raw_status(link, &raw);
			say("mi8sns: FastRPC edge status=%d open=%u\n", err, raw.open);
			if (!err && raw.open) {
				mi8_slpi_probe_attach(link, &attach, remote);
				if (attach.state == MI8_SLPI_REPLIED && !attach.remote_status) {
					mi8_slpi_listener_probe(link, remote, &attach);
				}

			}
		}
		struct mi8_qrtr_server servers[32];
		int count = mi8_glink_qrtr_servers(link, servers, 32);
		say("mi8motion: SLPI QRTR service count %d\n", count);
		for (int i = 0; i < count; i++) {
			say("mi8motion: service=%u version=%u instance=%u node=%u port=%u\n",
			    servers[i].service, servers[i].version, servers[i].instance,
			    servers[i].node, servers[i].port);
		}
		for (int i = 0; i < count; i++) {
			if (servers[i].service == 400 && servers[i].version == 1) {
				mi8_suid_discover(link, remote, &servers[i]);
				break;
			}
		}
	}
	mi8_hostsvc_destroy(domains);
	mi8_glink_destroy(link);
    mi8_listener_destroy();
}

static void
mi8_slpi_start_probe(uint32_t link_base, uint32_t span, const uint8_t *mdt, uint32_t bytes)
{
	extern unsigned long gPhysBase, gPhysSize;
	struct mi8_remote remote = { .remote = MI8_SLPI_HOST, .theirs_item = 481, .doorbell = 1u << 26 };
	vm_offset_t metadata = 0;
	bool loaded = false, started = false, load_state = false;
	const uint64_t end = MI8_SLPI_PHYS + MI8_SLPI_BYTES;

	say("mi8motion: XNU physical window %#lx+%#lx; SLPI %#x..%#llx\n",
	    gPhysBase, gPhysSize, MI8_SLPI_PHYS, (unsigned long long)end);
	if (!gPhysSize || (gPhysBase < end && gPhysBase + gPhysSize > MI8_SLPI_PHYS)) {
		say("mi8motion: refusing to use SLPI carved memory overlapping XNU\n");
		return;
	}
	if (!mi8_slpi_smem_prepare(&remote)) {
		say("mi8motion: SLPI SMEM preparation failed; cold boot required\n");
		return;
	}
	if (kmem_alloc(kernel_map, &metadata, PAGE_SIZE, KMA_KOBJECT | KMA_ZERO | KMA_DATA,
	    VM_KERN_MEMORY_IOKIT) != KERN_SUCCESS) {
		say("mi8motion: cannot stage SLPI metadata\n");
		goto out;
	}
	memcpy((void *)metadata, mdt, bytes);
	for (vm_offset_t line = metadata; line < metadata + PAGE_SIZE; line += 64) {
		__asm__ volatile ("dc civac, %0" : : "r" (line) : "memory");
	}
	settle();
	if (!rpmh_level("lcx.lvl", 384) || !rpmh_level("lmx.lvl", 384)) {
		say("mi8motion: SLPI proxy votes failed\n");
		goto out;
	}
	load_state = qmp_send("{class: image, res: load_state, name: slpi, val: on}");
	if (!load_state) {
		say("mi8motion: AOP declined SLPI load state\n");
		goto out;
	}
	loaded = mi8_slpi_scm("SLPI INIT_IMAGE", SCM_PAS_INIT_IMAGE, SCM_VALUE_AND_BUFFER, kvtophys(metadata), 0);
	if (!loaded ||
	    !mi8_slpi_scm("SLPI MEM_SETUP", SCM_PAS_MEM_SETUP, SCM_THREE_VALUES, MI8_SLPI_PHYS, span) ||
	    !mi8_slpi_copy(link_base, mdt)) {
		say("mi8motion: SLPI image staging failed\n");
		goto out;
	}
	ring(remote.doorbell);
	started = mi8_slpi_scm("SLPI AUTH_AND_RESET", SCM_PAS_AUTH_AND_RESET, SCM_ONE_VALUE, 0, 0);
	if (started) {
		uint64_t until = now_us() + 6000000;
		uint32_t state = 0, bytes_rx = 0;
		struct smp2p words;
		do {
			if (remote_words(&remote, &words)) {
				remote_listen(&remote, &words);
				state = dsp_state(&words);
				if (state & DSP_FATAL) {
					remote_crash_reason(&remote);
					break;
				}
				if ((state & DSP_READY) && remote_item(&remote, 480, &bytes_rx)) {
					break;
				}
			}
			delay_for_interval(2, NSEC_PER_MSEC);
		} while (!mi8_slpi_stopping() && now_us() < until);
		say("mi8motion: SLPI state=%#x rx_bytes=%u\n", state, bytes_rx);
		if (!mi8_slpi_stopping() && (state & (DSP_READY | DSP_FATAL)) == DSP_READY && bytes_rx) {
			mi8_slpi_qrtr(&remote);
		}
		remote_ask_to_stop(&remote, "SLPI", 1500);
	}
out:
	bool stopped = !loaded || mi8_slpi_scm("SLPI SHUTDOWN", SCM_PAS_SHUTDOWN, SCM_ONE_VALUE, 0, 0);
	if (!stopped) {
		say("mi8motion: SLPI shutdown returned error; leaving AOP vote active\n");
	} else if (load_state) {
		qmp_send("{class: image, res: load_state, name: slpi, val: off}");
	}
	if (slpi_rpc_page && stopped && mi8_slpi_rpc_assign(1ull << VMID_HLOS)) {
		kmem_free(kernel_map, slpi_rpc_page, PAGE_SIZE);
		slpi_rpc_page = 0;
		say("mi8sns: FastRPC dedicated page released\n");
	}
	if (metadata) {
		kmem_free(kernel_map, metadata, PAGE_SIZE);
	}
	say("mi8motion: SLPI start probe finished\n");
}

static bool
mi8_slpi_check_firmware(void)
{
	uint32_t bytes = 0, count, load_count = 0;
	uint64_t low = UINT64_MAX, high = 0;
	uint8_t *mdt = fs_slurp("image/slpi_dp.mdt", &bytes);
	bool valid = false;

	if (!mdt || bytes < 52 || bytes > PAGE_SIZE ||
	    memcmp(mdt, "\177ELF\1\1", 6) != 0 ||
	    mdt[28] != 52 || mdt[29] || mdt[30] || mdt[31] ||
	    mdt[42] != sizeof(struct elf_phdr) || mdt[43]) {
		say("mi8motion: missing or invalid SLPI ELF32 metadata (%u bytes)\n", bytes);
		goto out;
	}
	count = mdt[44] | mdt[45] << 8;
	if (count < 3 || count > 100 || count > (bytes - 52) / sizeof(struct elf_phdr)) {
		say("mi8motion: invalid SLPI program header count %u\n", count);
		goto out;
	}
	for (uint32_t i = 0; i < count; i++) {
		struct elf_phdr ph;
		struct fs_file file;
		char path[32];

		memcpy(&ph, mdt + 52 + i * sizeof(ph), sizeof(ph));
		if (ph.type != 1 || MDT_HASH(ph.flags) || ph.memory_size == 0) {
			continue;
		}
		if (!(ph.flags & MI8_MDT_RELOCATABLE) || ph.file_size > ph.memory_size) {
			say("mi8motion: unexpected SLPI segment %u flags or size\n", i);
			goto out;
		}
		if (ph.file_size) {
			snprintf(path, sizeof(path), "image/slpi_dp.b%02u", i);
			if (!fs_lookup(path, &file) || file.dir || file.size != ph.file_size) {
				say("mi8motion: SLPI segment %u has no matching split file\n", i);
				goto out;
			}
		}
		low = MIN(low, ph.paddr);
		high = MAX(high, (uint64_t)ph.paddr + ph.memory_size);
		load_count++;
	}
	if (!load_count || high - low > MI8_SLPI_BYTES || (low & 0xfff)) {
		say("mi8motion: SLPI segments do not fit reserved memory\n");
		goto out;
	}
	say("mi8motion: SLPI firmware OK: %u load segments, ELF %#llx..%#llx, relocated %#x..%#llx; reserved %#x bytes\n",
	    load_count, (unsigned long long)low, (unsigned long long)high,
	    MI8_SLPI_PHYS, (unsigned long long)(MI8_SLPI_PHYS + high - low), MI8_SLPI_BYTES);
	uint32_t start = 0;
	if (PE_parse_boot_argn("mi8_slpi_start", &start, sizeof(start)) && start == 1) {
		mi8_slpi_start_probe((uint32_t)low, (uint32_t)((high - low + 0xfff) & ~0xfffull), mdt, bytes);
	}
	valid = true;
out:
	if (mdt) {
		kfree_data(mdt, bytes);
	}
	return valid;
}

static void
mi8_ssc_compass_probe(__unused void *arg, __unused wait_result_t result)
{
	struct mi8_remote remote = { .remote = MI8_SLPI_HOST, .theirs_item = 481 };
	struct smp2p words;
	uint32_t line = 0, bytes = 0;
	uint32_t offset = smem_partition(SMEM_US, MI8_SLPI_HOST, &line, &bytes);
	const uint32_t items[] = { 430, 481, 478, 479, 480 };
	uint8_t probe;

	say("mi8motion: SLPI host=%u SMEM=%#x bytes=%#x cacheline=%u\n",
	    MI8_SLPI_HOST, offset, bytes, line);
	if (remote_words(&remote, &words)) {
		show_words("SLPI snapshot", &words);
	}
	for (unsigned i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
		uint32_t size = 0, at = remote_item(&remote, items[i], &size);
		say("mi8motion: SLPI item %u offset=%#x size=%u\n", items[i], at, size);
	}
	for (unsigned attempt = 0; attempt < 200 && !mi8_slpi_stopping(); attempt++) {
		if (redwood_ufs_read_named("modem", 0, &probe, 1) == 0) {
			mi8_slpi_check_firmware();
			goto done;
		}
		delay_for_interval(100, NSEC_PER_MSEC);
	}
	say("mi8motion: modem read timed out\n");
done:
	say("mi8motion: preflight finished\n");
	__atomic_store_n(&mi8_slpi_worker_live,false,__ATOMIC_RELEASE);
	thread_terminate(current_thread());
}

