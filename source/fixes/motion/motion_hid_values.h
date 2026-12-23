/* SPDX-License-Identifier: MIT */
#ifndef MI8_MOTION_HID_VALUES_H
#define MI8_MOTION_HID_VALUES_H
#include "redwood_motion.h"
#include <stdbool.h>
#include <string.h>
/* Raw HID vectors only: this does not assert axis verification or calibration. */
static inline bool rw_motion_hid_vector(const struct rw_motion_sample *s,
 uint32_t kind,uint64_t now_ns,uint64_t last_seq,double xyz[3])
{
 if(!s || !xyz || (kind!=RW_MOTION_ACCEL && kind!=RW_MOTION_MAG) ||
    s->version!=RW_MOTION_VERSION || s->size!=sizeof(*s) || s->kind!=kind ||
    !s->seq || s->seq<=last_seq || !s->time_ns || now_ns<s->time_ns ||
    now_ns-s->time_ns>500000000ull || s->accuracy<1 || s->accuracy>3)return false;
 double scale=kind==RW_MOTION_ACCEL?-1.0/9.80665:1.0;
 for(unsigned i=0;i<3;i++) {
  if((s->value_bits[i]&0x7f800000u)==0x7f800000u)return false;
  float value;memcpy(&value,&s->value_bits[i],sizeof(value));xyz[i]=(double)value*scale;
 }
 return true;
}
#endif