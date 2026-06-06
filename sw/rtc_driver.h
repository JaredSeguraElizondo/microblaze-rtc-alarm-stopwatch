#ifndef RTC_DRIVER_H
#define RTC_DRIVER_H

#include "xil_io.h"

// Dirección base asignada en el Address Editor de Vivado
#define RTC_BASE          0x44A20000

// Offsets de registros
#define RTC_TIME_REG      (RTC_BASE + 0x00)  // R:  [28:24]=HH [21:16]=MM [13:8]=SS
#define RTC_SET_REG       (RTC_BASE + 0x04)  // W:  [28:24]=HH [21:16]=MM
#define RTC_CTRL_REG      (RTC_BASE + 0x08)  // W:  [2]=LOAD [1]=EN [0]=RST
#define RTC_STATUS_REG    (RTC_BASE + 0x0C)  // R:  [0]=TICK_1HZ

// Macros de control
#define RTC_CTRL_RST      (0x01)
#define RTC_CTRL_EN       (0x02)
#define RTC_CTRL_LOAD     (0x04)

// Leer tiempo actual
static inline uint32_t rtc_read_raw(void) {
    return Xil_In32(RTC_TIME_REG);
}

static inline uint8_t rtc_get_hours(void) {
    return (uint8_t)((Xil_In32(RTC_TIME_REG) >> 24) & 0x1F);
}

static inline uint8_t rtc_get_minutes(void) {
    return (uint8_t)((Xil_In32(RTC_TIME_REG) >> 16) & 0x3F);
}

static inline uint8_t rtc_get_seconds(void) {
    return (uint8_t)((Xil_In32(RTC_TIME_REG) >> 8) & 0x3F);
}

// Configurar tiempo: detiene el RTC, carga el valor, reanuda
static inline void rtc_set_time(uint8_t hh, uint8_t mm) {
    Xil_Out32(RTC_CTRL_REG, RTC_CTRL_RST);               // resetear
    Xil_Out32(RTC_SET_REG,  ((uint32_t)hh << 24) |
                             ((uint32_t)mm << 16));        // escribir SET_REG
    Xil_Out32(RTC_CTRL_REG, RTC_CTRL_LOAD | RTC_CTRL_EN); // cargar y habilitar
}

// Habilitar / deshabilitar conteo
static inline void rtc_enable(void)  { Xil_Out32(RTC_CTRL_REG, RTC_CTRL_EN); }
static inline void rtc_disable(void) { Xil_Out32(RTC_CTRL_REG, 0x00); }
static inline void rtc_reset(void)   { Xil_Out32(RTC_CTRL_REG, RTC_CTRL_RST); }

#endif /* RTC_DRIVER_H */
