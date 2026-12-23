/* SPDX-License-Identifier: MIT */
#ifndef MI8_IMX363_MODE_H
#define MI8_IMX363_MODE_H
#include <stdbool.h>
#include <stdint.h>
#define MI8_IMX363_WIDTH 4032u
#define MI8_IMX363_HEIGHT 3024u
#define MI8_IMX363_PACKED_ROW_BYTES 5040u
struct mi8_imx363_bus {
 int (*read16)(void *, uint16_t, uint16_t *);
 /* Transport sends register/value most significant byte first. */
 int (*write)(void *, uint16_t, uint16_t, unsigned);
 void (*delay_us)(void *, unsigned);
 void *context;
};
/* Valid ID, software reset + 12 ms delay, pinned tables; leaves standby. */
int mi8_imx363_configure(const struct mi8_imx363_bus *bus);
/* Receiver alone calls enable after DMA buffers and CSI are ready. */
int mi8_imx363_stream(const struct mi8_imx363_bus *bus, bool enable);
#endif
