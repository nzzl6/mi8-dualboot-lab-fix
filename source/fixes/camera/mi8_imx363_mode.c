/* SPDX-License-Identifier: GPL-2.0
 * Pixel 3a register data retains Intel's GPL-2.0 notice in the included table.
 * Transport adapter for the staged Dipper camera implementation.
 */
#include "mi8_imx363_mode.h"
#ifdef KERNEL
#include <sys/errno.h>
#else
#include <errno.h>
#endif
#include <stddef.h>
struct mi8_imx363_reg { uint16_t address, value; uint8_t width; };
#include "imx363-pixel3a-mode.inc"
int mi8_imx363_configure(const struct mi8_imx363_bus *bus)
{
 if (!bus || !bus->read16 || !bus->write || !bus->delay_us) return EINVAL;
 uint16_t id;
 int error=bus->read16(bus->context,0x0016,&id);
 if (error) return error;
 if (id!=0x0363) return ENODEV;
 if ((error=mi8_imx363_stream(bus,false))) return error;
 if ((error=bus->write(bus->context,0x0103,1,1))) return error;
 bus->delay_us(bus->context,12000);
 for (size_t i=0;i<sizeof(imx363_program)/sizeof(imx363_program[0]);i++) {
  const struct mi8_imx363_reg *reg=&imx363_program[i];
  error=bus->write(bus->context,reg->address,reg->value,reg->width);
  if (error) return error;
 }
 return 0;
}
int mi8_imx363_stream(const struct mi8_imx363_bus *bus,bool enable)
{
 if (!bus || !bus->write) return EINVAL;
 return bus->write(bus->context,0x0100,enable?1:0,1);
}
