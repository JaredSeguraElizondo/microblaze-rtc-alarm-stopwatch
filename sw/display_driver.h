#ifndef DISPLAY_DRIVER_H
#define DISPLAY_DRIVER_H

#include "xil_io.h"
#include "xparameters.h"

#define DISP_BASE       XPAR_DISPLAY_CONTROLLER_S_0_BASEADDR

#define DISP_DIGITS     (DISP_BASE + 0x00) // W: [15:12]=d3 [11:8]=d2 [7:4]=d1 [3:0]=d0
#define DISP_CTRL       (DISP_BASE + 0x04) // W: [0]=enable [7:4]=blink_mask

// Máscaras de parpadeo por campo
#define DISP_BLINK_NONE   0x0
#define DISP_BLINK_ALL    0xF
#define DISP_BLINK_HOURS  0xC   // dígitos 3 y 2 (izquierda)
#define DISP_BLINK_MINS   0x3   // dígitos 1 y 0 (derecha)

static inline void display_enable(void) {
  Xil_Out32(DISP_CTRL, 0x00000001);
}
static inline void display_write(int d3, int d2, int d1, int d0) {
  Xil_Out32(DISP_DIGITS, ((d3&0xF)<<12)|((d2&0xF)<<8)|((d1&0xF)<<4)|(d0&0xF));
}
static inline void display_set_blink(int mask) {
  Xil_Out32(DISP_CTRL, 0x00000001 | ((mask & 0xF) << 4));
}
static inline void display_clear_blink(void) {
  Xil_Out32(DISP_CTRL, 0x00000001);
}

#endif /* DISPLAY_DRIVER_H */
