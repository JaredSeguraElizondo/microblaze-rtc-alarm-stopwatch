#ifndef RTC_DRIVER_H
#define RTC_DRIVER_H

#include "xil_io.h"
#include "xparameters.h"

#define RTC_BASE        XPAR_RTC_CONTROLLER_V1_0_0_BASEADDR

#define RTC_TIME_REG    (RTC_BASE + 0x00)  // R: [28:24]=HH [21:16]=MM [13:8]=SS
#define RTC_SET_REG     (RTC_BASE + 0x04)  // W: [28:24]=HH [21:16]=MM
#define RTC_CTRL_REG    (RTC_BASE + 0x08)  // W: [2]=LOAD [1]=EN [0]=RST
#define RTC_STATUS_REG  (RTC_BASE + 0x0C)  // R: [0]=TICK_1HZ

#define RTC_CTRL_RST    0x01
#define RTC_CTRL_EN     0x02
#define RTC_CTRL_LOAD   0x04

static inline unsigned int rtc_get_hours(void) {
    return (Xil_In32(RTC_TIME_REG) >> 24) & 0x1F;
}
static inline unsigned int rtc_get_minutes(void) {
    return (Xil_In32(RTC_TIME_REG) >> 16) & 0x3F;
}
static inline unsigned int rtc_get_seconds(void) {
    return (Xil_In32(RTC_TIME_REG) >> 8) & 0x3F;
}
static inline void rtc_set_time(unsigned int hh, unsigned int mm) {
    Xil_Out32(RTC_CTRL_REG, RTC_CTRL_RST);
    Xil_Out32(RTC_SET_REG,  (hh << 24) | (mm << 16));
    Xil_Out32(RTC_CTRL_REG, RTC_CTRL_LOAD | RTC_CTRL_EN);
}
static inline void rtc_enable(void)  { Xil_Out32(RTC_CTRL_REG, RTC_CTRL_EN); }
static inline void rtc_disable(void) { Xil_Out32(RTC_CTRL_REG, 0x00); }
static inline void rtc_reset(void)   { Xil_Out32(RTC_CTRL_REG, RTC_CTRL_RST); }

#endif /* RTC_DRIVER_H */
