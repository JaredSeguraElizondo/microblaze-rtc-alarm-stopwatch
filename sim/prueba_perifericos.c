/******************************************************************************
 * Copyright (C) 2023 Advanced Micro Devices, Inc. All Rights Reserved.
 * SPDX-License-Identifier: MIT
 ******************************************************************************/
/*
 * helloworld.c: simple test application
 *
 * This application configures UART 16550 to baud rate 9600.
 * PS7 UART (Zynq) is not initialized by this application, since
 * bootrom/bsp configures it to baud rate 115200
 *
 * ------------------------------------------------
 * | UART TYPE   BAUD RATE                        |
 * ------------------------------------------------
 *   uartns550   9600
 *   uartlite    Configurable only in HW design
 *   ps7_uart    115200 (configured by bootrom/bsp)
 */

#include "platform.h"
#include "xparameters.h"
#include "xil_io.h"
#include "xil_printf.h"
#include <unistd.h>

// ============================================================
// GPIO — acceso directo por puntero volátil
// Canal 1 (0x40000000): botones, 4 bits entrada
// Canal 2 (0x40000008): LEDs,   16 bits salida
// ============================================================
volatile unsigned int *btn  = (unsigned int *)0x40000000;
volatile unsigned int *leds = (unsigned int *)0x40000008;

// ============================================================
// Display Controller — dirección confirmada en xparameters.h
// 0x00 DIGITS: [15:12]=d3 [11:8]=d2 [7:4]=d1 [3:0]=d0
// 0x04 CTRL:   [0]=enable [7:4]=blink_mask
// ============================================================
#define DISP_BASE       XPAR_DISPLAY_CONTROLLER_S_0_BASEADDR
#define DISP_DIGITS     (DISP_BASE + 0x00)
#define DISP_CTRL       (DISP_BASE + 0x04)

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

// ============================================================
// RTC Controller — dirección confirmada en xparameters.h
// ============================================================
#define RTC_BASE        XPAR_RTC_CONTROLLER_V1_0_0_BASEADDR
#define RTC_TIME_REG    (RTC_BASE + 0x00)
#define RTC_SET_REG     (RTC_BASE + 0x04)
#define RTC_CTRL_REG    (RTC_BASE + 0x08)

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

// ============================================================
// Utilidades
// ============================================================
static void delay_cycles(int n) {
    volatile int i;
    for (i = 0; i < n; i++) asm volatile("nop");
}

static void wait_release(unsigned int mask) {
    while (*btn & mask) delay_cycles(10000);
    delay_cycles(200000);
}

// ============================================================
// Programa de prueba — P1 a P6
// ============================================================
int main(void) {
    init_platform();

    xil_printf("\r\n=== PRUEBA DE PERIFERICOS ===\r\n");

    // ----------------------------------------------------------
    // P1 — Display: encender y mostrar 1234
    // ----------------------------------------------------------
    xil_printf("[P1] Display: mostrando 1-2-3-4\r\n");
    display_enable();
    display_write(1, 2, 3, 4);
    sleep(2);

    // ----------------------------------------------------------
    // P2 — Display: parpadeo de horas (dígitos 3 y 2)
    // ----------------------------------------------------------
    xil_printf("[P2] Display: parpadeo HORAS (izquierda)\r\n");
    display_set_blink(0xC);
    sleep(2);

    // ----------------------------------------------------------
    // P3 — Display: parpadeo de minutos (dígitos 1 y 0)
    // ----------------------------------------------------------
    xil_printf("[P3] Display: parpadeo MINUTOS (derecha)\r\n");
    display_set_blink(0x3);
    sleep(2);
    display_clear_blink();

    // ----------------------------------------------------------
    // P4 — RTC: configurar 13:45 y leer de vuelta
    // ----------------------------------------------------------
    xil_printf("[P4] RTC: configurando 13:45\r\n");
    rtc_set_time(13, 45);
    sleep(1);
    unsigned int hh = rtc_get_hours();
    unsigned int mm = rtc_get_minutes();
    unsigned int ss = rtc_get_seconds();
    xil_printf("[P4] RTC leido: %02d:%02d:%02d ", hh, mm, ss);
    if (hh == 13 && mm == 45)
        xil_printf("-> PASS\r\n");
    else
        xil_printf("-> FAIL (esperado 13:45)\r\n");

    // ----------------------------------------------------------
    // P5 — RTC: verificar que avanza
    // ----------------------------------------------------------
    xil_printf("[P5] RTC: esperando 5 segundos...\r\n");
    unsigned int ss_ini = rtc_get_seconds();
    sleep(5);
    unsigned int ss_fin = rtc_get_seconds();
    xil_printf("[P5] SS inicial=%02d  SS final=%02d ", ss_ini, ss_fin);
    // Acepta wrap-around de segundos
    int delta = (int)ss_fin - (int)ss_ini;
    if (delta < 0) delta += 60;
    if (delta >= 4 && delta <= 6)
        xil_printf("-> PASS\r\n");
    else
        xil_printf("-> FAIL (delta=%d, esperado ~5)\r\n", delta);

    // Mostrar RTC en el display mientras corre la prueba de botones
    hh = rtc_get_hours();
    mm = rtc_get_minutes();
    display_write(hh/10, hh%10, mm/10, mm%10);

    // ----------------------------------------------------------
    // P6 — GPIO: lectura de botones y reflejo en LEDs
    // Presiona cada botón físico y verifica que cambia el bit
    // ----------------------------------------------------------
    xil_printf("[P6] GPIO: presiona botones (30 lecturas, 300ms c/u)\r\n");
    xil_printf("     btn[0]=T18  btn[1]=W19  btn[2]=T17  btn[3]=U17\r\n");
    *leds = 0x0000;

    int i;
    for (i = 0; i < 30; i++) {
        unsigned int b = *btn & 0xF;
        *leds = (unsigned int)b;          // reflejar los 4 bits en LEDs
        xil_printf("[P6] btn=0x%X\r\n", b);
        delay_cycles(3000000);            // ~300ms a 100MHz
    }

    // ----------------------------------------------------------
    // Fin de pruebas
    // ----------------------------------------------------------
    *leds  = 0x0000;
    display_write(0, 0, 0, 0);
    display_clear_blink();
    xil_printf("\r\n=== FIN DE PRUEBAS ===\r\n");
    xil_printf("Revisa PASS/FAIL arriba y el display/LEDs fisicamente.\r\n");

    cleanup_platform();
    return 0;
}
