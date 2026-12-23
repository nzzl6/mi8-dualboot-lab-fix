#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#define __unused __attribute__((unused))
#define PAGE_SIZE 16384ul
#define VM_WIMG_IO 0
#define NSEC_PER_MSEC 1000000
#define NSEC_PER_SEC 1000000000
#define MI8_CAMERA_HOST_TEST 1
typedef uintptr_t vm_offset_t;
typedef int wait_result_t;
typedef void *event_t;
#define THREAD_UNINT 0
#define THREAD_CONTINUE_NULL NULL
static unsigned slept_ms, blocks, first_spmi_sleep;
static bool physical_id_power_active, id_rail_enabled;
static bool eeprom_write_scope, eeprom_vio_active;
static void assert_wait_timeout(event_t e,unsigned mode,unsigned ms,unsigned scale) {
 assert(e && mode==THREAD_UNINT && ms<=60000 && scale==NSEC_PER_MSEC); assert(!physical_id_power_active && !id_rail_enabled); if(eeprom_write_scope) assert(!eeprom_vio_active); slept_ms+=ms;
}
static void thread_block(void *continuation) { assert(!continuation); blocks++; }

struct cell { uintptr_t a; uint32_t v; } cells[1024];
static unsigned cell_count, maps, live_maps, bad_map, spmi_ops, bad_spmi, rail_ops, bad_rail;
static unsigned clock_fault, tests, pin_writes, pmic_writes, io_votes, eeprom_gpio75_writes;
static unsigned eeprom_reply[700], eeprom_reply_count, eeprom_reply_at;
static uint32_t eeprom_fingerprint;
static bool eeprom_recorded;
static unsigned trace, power_high, reset_high, clock_on, clock_off, reset_assert_after_clock;
static uint32_t selected_reg, selected_channel, spmi_status, write_data, l22_enabled, vio_enabled, bob_enabled;
static uint8_t pmic[256], initial_pmic[256], subtype;
static uint32_t *slot(uintptr_t a) {
 for(unsigned i=0;i<cell_count;i++) if(cells[i].a==a) return &cells[i].v;
 assert(cell_count<1024); cells[cell_count]=(struct cell){a,0}; return &cells[cell_count++].v;
}
static uint32_t rd(uintptr_t a) {
 if(a==0x03d11004 && eeprom_reply_at<eeprom_reply_count && (*slot(0x0354b004)&2))
  return (*slot(a)&2)|eeprom_reply[eeprom_reply_at++];
 if(a==0x0c440000) return 0x50000000;
 if(a==0x0c440004) return 4;
 if(a>=0x0c440900 && a<0x0c440910) { const unsigned ids[]={0xca,0x180,0x3a0,0x155}; return ids[(a-0x0c440900)/4]<<8; }
 if(a==0x0c40a700) return 0;
 if((a>=0x0e600000 && a<0x0e600200 && (a&0x7f)==8) || a==0x0c600008) return spmi_status;
 if(a>=0x0e600000 && a<0x0e600200 && (a&0x7f)==24) {
  if(!selected_channel) return selected_reg==4?0x10:selected_reg==5?subtype:pmic[selected_reg];
  unsigned enabled=selected_channel==1?vio_enabled:selected_channel==2?bob_enabled:l22_enabled;
  return (selected_reg==8 || selected_reg==0x46) && enabled ? 0x80:0;
 }
 if(a==0x0ad0b138) return clock_fault==2?0:(*slot(0x0ad0b134)&1?1u<<15:1u<<16);
 if(a==0x0010b02c && clock_fault==1) return *slot(a)|(1u<<31);
 if(a==0x0ad02000) return *slot(a)|((*slot(0x0ad0202c)&1)&&clock_fault!=3?1u<<31:0);
 if(a==0x0ad04004) return clock_fault==4?*slot(a):0;
 if(a==0x0ad0401c && clock_fault==5) return *slot(a)|(1u<<31);
 if(a>=0x03500000 && a<0x03e00000 && (a&0xfff)==4) {
  uint32_t io=*slot(a), cfg=*slot(a-4);
  return (io&2)|((cfg&(1u<<9))?((io&2)>>1):1);
 }
 return *slot(a);
}
static void wr(uintptr_t a,uint32_t v) {
 trace++;
 if(a==0x0354b004) eeprom_vio_active=(v&2)!=0;
 if(eeprom_write_scope) {
  assert(a==0x03d11000 || a==0x03d11004 || a==0x03d12000 || a==0x03d12004 || a==0x0354b000 || a==0x0354b004);
  if(a==0x0354b000 || a==0x0354b004) eeprom_gpio75_writes++;
 }
 if(a==0x03d0c004) physical_id_power_active=(v&2)!=0;
 if(a==0x03977004 && (v&2)) reset_high=trace;
 if(a==0x03977004 && !(v&2) && clock_on && !reset_assert_after_clock) reset_assert_after_clock=trace;
 if(a==0x0ad0401c && (v&1)) clock_on=trace;
 if(a==0x0ad0401c && !(v&1) && clock_on) clock_off=trace;

 if(a==0x0c600010) write_data=v;
 if((a>=0x0e600000 && a<0x0e600200 && (a&0x7f)==0) || a==0x0c600000) {
  if(!spmi_ops) first_spmi_sleep=slept_ms;
  selected_channel=a>=0x0e600000?(unsigned)(a-0x0e600000)/0x80:0;
  selected_reg=(v>>4)&255; spmi_status=++spmi_ops==bad_spmi?0:1;
  if(a==0x0c600000 && spmi_status) { pmic[selected_reg]=write_data; pmic_writes++; if(selected_reg==0x46 && (write_data&0x80)) power_high=trace; }
 }
 if(a>=0x03500000 && a<0x03e00000) pin_writes++;
 *slot(a)=v;
}
static uintptr_t ml_io_map_unmappable(uintptr_t a,size_t n __unused,int mode __unused) {
 if(++maps==bad_map) return 0; live_maps++; return a;
}
static void ml_io_unmap(uintptr_t a __unused,size_t n __unused) { assert(live_maps); live_maps--; }
static void settle(void) {}
static void delay(unsigned n __unused) {}
static void delay_for_interval(unsigned n __unused,unsigned scale __unused) {}
static void say(const char *s,...) {
 if(!strcmp(s,"mi8cam: eeprom bytes=%u fingerprint=%#x\n")) {
  va_list ap; va_start(ap,s); assert(va_arg(ap,unsigned)==64);
  eeprom_fingerprint=va_arg(ap,unsigned); eeprom_recorded=true; va_end(ap);
 }
}
static void redwood_spmi_lock(void) {}
static void redwood_spmi_unlock(void) {}
static int rail_position(const char *name,unsigned level __unused,unsigned *address,bool show __unused) { *address=!strcmp(name,"vsa1")?0x41000:!strcmp(name,"bobb1")?0x42000:0x40000; return 0; }
static bool rpmh_write(const char *name __unused,unsigned address,unsigned value) {
 if(address==0x41004) io_votes++;
 if(++rail_ops==bad_rail) return false;
 if(address==0x40004) l22_enabled=value; if(address==0x41004) vio_enabled=value; if(address==0x42004) bob_enabled=value; id_rail_enabled=l22_enabled || bob_enabled; return true;
}
static bool rpmh_level_pos(const char *name __unused,unsigned level __unused) { return true; }
static void *current_thread(void) { return NULL; }
static void thread_terminate(void *t __unused) {}
static int mi8_raw_dev_make(void) { __builtin_trap(); }
#include "mi8_camera_probe.c.inc"
static void reset(void) {
 cell_count=maps=live_maps=spmi_ops=rail_ops=pin_writes=pmic_writes=0;
 trace=power_high=reset_high=clock_on=clock_off=reset_assert_after_clock=0;
 io_votes=eeprom_gpio75_writes=0; eeprom_write_scope=eeprom_vio_active=false; eeprom_reply_count=eeprom_reply_at=0; eeprom_recorded=false; eeprom_fingerprint=0;
 physical_id_power_active=id_rail_enabled=false; mi8_cam_power_transaction=false; slept_ms=blocks=first_spmi_sleep=0; mi8_cam_start_delay_ms=mi8_cam_checkpoint_ms=0;
 bad_map=bad_spmi=bad_rail=clock_fault=l22_enabled=vio_enabled=bob_enabled=0;
 memset(pmic,0,sizeof(pmic)); pmic[0x41]=0x80; pmic[0x42]=0xa2; pmic[0x45]=0x10;
 memcpy(initial_pmic,pmic,sizeof(pmic)); subtype=0x10; spmi_status=1;
 *slot(0x0ad0b134)=1;
}
static void restored(void) {
 /* L22 is intentionally kept voted once acquired (Bergamota 3081). */
 assert(!io_votes); assert(!mi8_cam_power_transaction); assert(!live_maps); assert(!vio_enabled && !bob_enabled);
 assert(!memcmp(pmic,initial_pmic,sizeof(pmic)));
 for(unsigned i=0;i<cell_count;i++) {
  uintptr_t a=cells[i].a;
  if(a>=0x03500000 && a<0x03e00000) assert(cells[i].v==0);
 }
 assert(*slot(0x0ad0b134)==1); assert(!*slot(0x0ad0202c));
 assert(!(*slot(0x0010b020)&1)); assert(!(*slot(0x0010b02c)&1)); tests++;
}
/* Script incoming SDA samples for the real bitbang code, including ACKs,
 * repeated START, 64 changing data bytes and the final released bus. */
static void reply_byte(unsigned byte) {
 for(unsigned bit=0x80;bit;bit>>=1) eeprom_reply[eeprom_reply_count++]=!!(byte&bit);
 eeprom_reply[eeprom_reply_count++]=0;
}
static uint32_t reply_read(void) {
 eeprom_reply[eeprom_reply_count++]=1;
 reply_byte(0xa0); reply_byte(0); reply_byte(0);
 eeprom_reply[eeprom_reply_count++]=1; reply_byte(0xa1);
 uint32_t fingerprint=2166136261u;
 for(unsigned byte=0;byte<64;byte++) {
  for(unsigned bit=0x80;bit;bit>>=1) eeprom_reply[eeprom_reply_count++]=!!(byte&bit);
  eeprom_reply[eeprom_reply_count++]=byte==63;
  fingerprint=(fingerprint^byte)*16777619u;
 }
 eeprom_reply[eeprom_reply_count++]=1;
 return fingerprint;
}
int main(void) {
 reset(); mi8_imx363_read_id(); assert(pin_writes && pmic_writes);
 assert(power_high && power_high<reset_high && reset_high<clock_on);
 assert(clock_off && clock_off<reset_assert_after_clock); restored();
 for(unsigned i=1;i<=40;i++) { reset(); bad_map=i; mi8_imx363_read_id(); restored(); }
 for(unsigned i=1;i<=20;i++) { reset(); bad_spmi=i; mi8_imx363_read_id(); restored(); }
 for(unsigned i=1;i<=6;i++) { reset(); bad_rail=i; mi8_imx363_read_id(); restored(); }
 for(unsigned i=1;i<=5;i++) { reset(); clock_fault=i; assert(mi8_imx363_read_id()==EIO); restored(); }
 for(unsigned i=0x12;i<=0x13;i++) { reset(); subtype=i; mi8_imx363_read_id(); assert(!pmic_writes); restored(); }
 reset(); struct mi8_cam_pmic p={.read_port=0x0e600000,.write_port=0x0c600000};
 unsigned regs[]={0x41,0x42,0x45,0x44,0x40,0x46};
 for(unsigned i=0;i<6;i++) p.saved[i]=pmic[regs[i]];
 assert(mi8_cam_pmic_enable(&p)); assert(pmic[0x45]==2); assert(pmic[0x44]==0x80); assert((pmic[0x40]&3)==1);
 mi8_cam_pmic_close(&p); restored();
 reset(); bad_rail=7; assert(mi8_imx363_read_id()==EIO); assert(bob_enabled && !live_maps); tests++;
 reset(); bad_rail=8; assert(mi8_imx363_read_id()==EIO); assert(l22_enabled && !live_maps); tests++;
 reset(); mi8_camera_staged_thread(NULL,0); assert(!pin_writes && !pmic_writes && !rail_ops && !maps); restored();
 reset(); mi8_camera_staged_thread((void*)1,0); assert(!pin_writes && !pmic_writes && !rail_ops); restored();
 reset(); (void)mi8_cam_eeprom(); restored();
 reset(); mi8_cam_start_delay_ms=10000; mi8_cam_checkpoint_ms=1000;
 mi8_camera_staged_thread(NULL,0); assert(!slept_ms && !blocks && !maps); restored();
 reset(); mi8_cam_start_delay_ms=10000; mi8_cam_checkpoint_ms=1000;
 mi8_camera_staged_thread((void*)1,0); assert(slept_ms==13000 && blocks==4 && !pin_writes && !pmic_writes && !rail_ops); restored();
 reset(); mi8_cam_checkpoint_ms=1000; (void)mi8_cam_eeprom(); assert(!spmi_ops && !rail_ops); restored();
 reset(); mi8_cam_checkpoint_ms=1000; (void)mi8_imx363_read_id(); assert(slept_ms && !physical_id_power_active); restored();
 reset(); eeprom_write_scope=true; (void)mi8_cam_eeprom(); assert(!spmi_ops && !rail_ops && eeprom_gpio75_writes>=2); eeprom_write_scope=false; restored();
 for(unsigned i=1;i<=3;i++) {
  reset(); mi8_cam_checkpoint_ms=1000; bad_map=i;
  assert(mi8_cam_eeprom()==EIO && !eeprom_gpio75_writes); restored();
 }
 reset(); mi8_cam_checkpoint_ms=1000; eeprom_write_scope=true;
 uint32_t wanted=reply_read();
 assert(mi8_cam_eeprom()==0 && eeprom_recorded && eeprom_fingerprint==wanted);
 assert(eeprom_reply_at==eeprom_reply_count && slept_ms==4000 && blocks==4);
 eeprom_write_scope=false; restored();
 reset(); mi8_cam_checkpoint_ms=1000; eeprom_write_scope=true;
 reply_read(); eeprom_reply[9]=1; /* first slave-address NACK */
 assert(mi8_cam_eeprom()==EIO && !eeprom_recorded);
 assert(slept_ms==4000 && blocks==4);
 eeprom_write_scope=false; restored();
 printf("Camera resource failure tests PASS: %u scenarios\n",tests);
 return 0;
}
