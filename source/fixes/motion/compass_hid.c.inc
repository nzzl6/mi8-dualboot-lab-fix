/* SPDX-License-Identifier: MIT */
#include "redwood_motion.h"
#include "motion_hid_values.h"
#include <sys/ioctl.h>
typedef IOHIDEventRef (*mi8_hid_vector_event)(CFAllocatorRef,uint64_t,double,double,double,uint32_t);
static void *mi8_motion_hid_thread(void *opaque)
{
 IOHIDEventSystemClientRef client=opaque;
 struct rw_motion_state state;
 const unsigned kinds[]={RW_MOTION_ACCEL,RW_MOTION_MAG};
 const int usages[]={0x03,0x0a};
 const char *const names[]={"Mi 8 accelerometer","Mi 8 magnetometer"};
 mi8_hid_vector_event create[]={
  (mi8_hid_vector_event)dlsym(RTLD_DEFAULT,"IOHIDEventCreateAccelerometerEvent"),
  (mi8_hid_vector_event)dlsym(RTLD_DEFAULT,"IOHIDEventCreateCompassEvent")};
 IOHIDServiceClientRef services[2]={NULL,NULL};
 uint64_t sent[2]={0},forwarded[2]={0};unsigned rejected[2]={0};
 mach_timebase_info_data_t timebase={0};
 int fd=open("/dev/redwood-motion",O_RDONLY|O_CLOEXEC);
 if(fd<0)return NULL;
 if(mach_timebase_info(&timebase)!=KERN_SUCCESS || !timebase.numer || !timebase.denom || !create[0] || !create[1]) {
  say("mi8compass: HID vector constructors/timebase unavailable\n");goto out;
 }
 uint64_t report_at=0;
 for(;;) {
  if(ioctl(fd,RW_MOTION_GET_STATE,&state)!=0 || state.version!=RW_MOTION_VERSION || state.size!=sizeof(state))break;
  uint64_t now=(uint64_t)(((__uint128_t)mach_absolute_time()*timebase.numer)/timebase.denom);
  for(unsigned i=0;i<2;i++) {
   const struct rw_motion_sample *s=&state.samples[kinds[i]-1];double xyz[3];
   if(!(state.available_mask&(1u<<(kinds[i]-1))) || !rw_motion_hid_vector(s,kinds[i],now,sent[i],xyz))continue;
   if(!services[i]) {
    services[i]=make_service(client,names[i],0xff00,usages[i],false);
    if(!services[i]) {say("mi8compass: HID service %#x unavailable\n",usages[i]);goto out;}
   }
   uint64_t timestamp=(uint64_t)(((__uint128_t)s->time_ns*timebase.denom)/timebase.numer);
   IOHIDEventRef event=create[i](NULL,timestamp,xyz[0],xyz[1],xyz[2],0);
   if(!event)continue;
   Boolean delivered=IOHIDVirtualServiceClientDispatchEvent(services[i],event);CFRelease(event);
   if(delivered) {sent[i]=s->seq;forwarded[i]++;} else rejected[i]++;
   if(forwarded[i]==1 || (rejected[i] && rejected[i]%128==0))
    say("mi8compass: HID kind=%u dispatch=%u xyz=%.5f,%.5f,%.5f accuracy=%u flags=%#x\n",
        kinds[i],delivered,xyz[0],xyz[1],xyz[2],s->accuracy,s->flags);
  }
  if(now>=report_at) {
   say("mi8compass: live forwarded=%llu/%llu rejected=%u/%u seq=%llu/%llu age_ms=%llu/%llu\n",
       (unsigned long long)forwarded[0],(unsigned long long)forwarded[1],rejected[0],rejected[1],
       (unsigned long long)sent[0],(unsigned long long)sent[1],
       (unsigned long long)(now>=state.samples[0].time_ns?(now-state.samples[0].time_ns)/1000000:0),
       (unsigned long long)(now>=state.samples[2].time_ns?(now-state.samples[2].time_ns)/1000000:0));
   report_at=now+5000000000ull;
  }
  usleep(40000);
 }
 say("mi8compass: HID feed stopped accel_seq=%llu mag_seq=%llu\n",(unsigned long long)sent[0],(unsigned long long)sent[1]);
out:
 for(unsigned i=0;i<2;i++)if(services[i]) {IOHIDVirtualServiceClientRemove(services[i]);CFRelease(services[i]);}
 close(fd);return NULL;
}