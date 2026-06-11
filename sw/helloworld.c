#include "platform.h"
#include "xparameters.h"
#include "xil_io.h"
#include <unistd.h>
#include "rtc_driver.h"
#include "display_driver.h"

// ============================================================
// GPIO — punteros volátiles
// Canal 1 (0x40000000): botones  — 4 bits entrada
// Canal 2 (0x40000008): LEDs     — 16 bits salida
// ============================================================
volatile unsigned int *btn  = (unsigned int *)0x40000000;
volatile unsigned int *leds = (unsigned int *)0x40000008;

// Registros de dirección del GPIO (TRI: 1=entrada, 0=salida)
#define GPIO_TRI    (*(volatile unsigned int *)0x40000004)
#define GPIO2_TRI   (*(volatile unsigned int *)0x4000000C)

// ============================================================
// Buzzer — AXI Timer en modo PWM (salida pwm0_0)
// Timer 0 controla el período, Timer 1 el ciclo de trabajo
// ============================================================
#define TIMER_BASE  XPAR_AXI_TIMER_0_BASEADDR
#define TCSR0       (TIMER_BASE + 0x00)
#define TLR0        (TIMER_BASE + 0x04)
#define TCSR1       (TIMER_BASE + 0x10)
#define TLR1        (TIMER_BASE + 0x14)
#define TIMER_CLK   100000000U

static void buzzer_start(unsigned int freq_hz) {
    unsigned int period = TIMER_CLK / freq_hz;
    unsigned int high   = period / 2;

    Xil_Out32(TLR0, period - 2);
    Xil_Out32(TLR1, high - 2);

    // LOAD phase — Timer0: PWMA(9)|GENT(2)|UDT(1)|LOAD(5)|ARHT(4) = 0x236
    //              Timer1: GENT(2)|UDT(1)|LOAD(5)|ARHT(4)         = 0x036 (no PWMA)
    Xil_Out32(TCSR0, 0x00000236U);
    Xil_Out32(TCSR1, 0x00000036U);

    // RUN phase — Timer1 first, then Timer0
    Xil_Out32(TCSR1, 0x00000096U);  // GENT|UDT|ENT|ARHT
    Xil_Out32(TCSR0, 0x00000296U);  // PWMA|GENT|UDT|ENT|ARHT
}

static void buzzer_stop(void) {
    Xil_Out32(TCSR0, 0x00000000U);
    Xil_Out32(TCSR1, 0x00000000U);
}

// ============================================================
// Modos
// ============================================================
#define MODE_CLOCK      0
#define MODE_STOPWATCH  1
#define MODE_ALARM      2
#define MODE_SET_ALARM  3

int g_mode = MODE_CLOCK;

// ============================================================
// Estado global
// g_hours/g_minutes/g_seconds eliminados — el RTC los provee
// ============================================================

// Cronómetro (sigue siendo por software)
int g_sw_seconds      = 0;
int g_sw_centiseconds = 0;
int g_sw_running      = 0;

// Alarma
int g_alarm_hours        = 6;
int g_alarm_minutes      = 0;
int g_alarm_enabled      = 0;
int g_alarm_active       = 0;
int g_alarm_seconds_cnt  = 0;
int g_alarm_config_field = 0;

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
// LEDs — usa segundos del RTC para parpadeo de 1Hz
// ============================================================
static void update_leds(void) {
    unsigned int ss = rtc_get_seconds();

    if (g_alarm_active) {
        *leds = (ss % 2 == 0) ? 0xFFFFU : 0x0000U;
        return;
    }
    if (g_mode == MODE_CLOCK) {
        unsigned int l = 0x0002U;
        if (ss % 2 == 0)     l |= 0x0001U;
        if (g_alarm_enabled) l |= 0x0004U;
        *leds = l;
    } else if (g_mode == MODE_STOPWATCH) {
        *leds = g_sw_running ? 0x000CU : 0x0004U;
    } else {
        unsigned int l = 0x0008U;
        if (g_alarm_enabled) l |= 0x0004U;
        *leds = l;
    }
}

// ============================================================
// Verificación de alarma — se llama al detectar cambio de segundo
// ============================================================
static void check_alarm(void) {
    if (!g_alarm_enabled || g_alarm_active) return;
    if (rtc_get_hours()   == (unsigned int)g_alarm_hours   &&
        rtc_get_minutes() == (unsigned int)g_alarm_minutes &&
        rtc_get_seconds() == 0) {
        g_alarm_active      = 1;
        g_alarm_seconds_cnt = 0;
        buzzer_start(5000); // 5 kHz
    }
}

// ============================================================
// Modo Reloj
// ============================================================
static void run_clock_mode(void) {
    int i;
    unsigned int b = *btn & 0xF;
    unsigned int hh, mm;

    // btn[0] = incrementar horas
    if (b & 0x01) {
        wait_release(0x01);
        hh = (rtc_get_hours() + 1) % 24;
        mm = rtc_get_minutes();
        rtc_set_time(hh, mm);
        display_write(hh/10, hh%10, mm/10, mm%10);
        return;
    }

    // btn[3] = incrementar minutos
    if (b & 0x08) {
        wait_release(0x08);
        hh = rtc_get_hours();
        mm = (rtc_get_minutes() + 1) % 60;
        rtc_set_time(hh, mm);
        display_write(hh/10, hh%10, mm/10, mm%10);
        return;
    }

    // btn[2] = SET — parpadeo de confirmación
    if (b & 0x04) {
        wait_release(0x04);
        for (i = 0; i < 3; i++) {
            display_set_blink(DISP_BLINK_ALL);
            delay_cycles(400000);
            display_clear_blink();
            delay_cycles(400000);
        }
        hh = rtc_get_hours(); mm = rtc_get_minutes();
        display_write(hh/10, hh%10, mm/10, mm%10);
        return;
    }

    // Visualización normal — RTC es la fuente de verdad
    hh = rtc_get_hours(); mm = rtc_get_minutes();
    display_write(hh/10, hh%10, mm/10, mm%10);
    display_clear_blink();
    update_leds();

    // Esperar ~1 segundo muestreando botones cada 80000 ciclos
    for (i = 0; i < 100; i++) {
        delay_cycles(80000);
        if (*btn & 0xF) return;
    }
}

// ============================================================
// Modo Cronómetro
// ============================================================
static void run_stopwatch_mode(void) {
    unsigned int b = *btn & 0xF;

    if (b & 0x01) { wait_release(0x01); g_sw_running = 1; return; }
    if (b & 0x08) { wait_release(0x08); g_sw_running = 0; return; }
    if (b & 0x04) {
        wait_release(0x04);
        g_sw_running = 0; g_sw_seconds = 0; g_sw_centiseconds = 0;
        display_write(0, 0, 0, 0);
        return;
    }

    display_write(g_sw_seconds/10,      g_sw_seconds%10,
                  g_sw_centiseconds/10, g_sw_centiseconds%10);
    display_clear_blink();
    update_leds();
    delay_cycles(80000); // base de tiempo ~1 centésima (aprox.)

    if (g_sw_running) {
        g_sw_centiseconds++;
        if (g_sw_centiseconds >= 100) {
            g_sw_centiseconds = 0;
            g_sw_seconds++;
            if (g_sw_seconds >= 100) {
                g_sw_seconds = 99; g_sw_centiseconds = 99;
                g_sw_running = 0;
            }
        }
    }
}

// ============================================================
// Modo Alarma
// ============================================================
static void run_alarm_mode(void) {
    unsigned int b = *btn & 0xF;

    if (b & 0x04) {
        wait_release(0x04);
        g_mode = MODE_SET_ALARM;
        g_alarm_config_field = 0;
        return;
    }
    if (b & 0x01) {
        wait_release(0x01);
        g_alarm_enabled = !g_alarm_enabled;
        return;
    }

    display_write(g_alarm_hours/10,   g_alarm_hours%10,
                  g_alarm_minutes/10, g_alarm_minutes%10);
    display_set_blink(g_alarm_enabled ? DISP_BLINK_NONE : DISP_BLINK_ALL);
    update_leds();
    delay_cycles(80000);
}

// ============================================================
// Modo Configuración de Alarma
// ============================================================
static void run_set_alarm_mode(void) {
    int i;
    unsigned int b = *btn & 0xF;

    // btn[1] = cancelar
    if (b & 0x02) {
        wait_release(0x02);
        g_mode = MODE_ALARM;
        return;
    }
    // btn[0] = +1 al campo activo
    if (b & 0x01) {
        wait_release(0x01);
        if (g_alarm_config_field == 0)
            g_alarm_hours   = (g_alarm_hours   + 1) % 24;
        else
            g_alarm_minutes = (g_alarm_minutes + 1) % 60;
        return;
    }
    // btn[3] = -1 al campo activo
    if (b & 0x08) {
        wait_release(0x08);
        if (g_alarm_config_field == 0)
            g_alarm_hours   = (g_alarm_hours   + 23) % 24;
        else
            g_alarm_minutes = (g_alarm_minutes + 59) % 60;
        return;
    }
    // btn[2] = avanzar campo / confirmar
    if (b & 0x04) {
        wait_release(0x04);
        if (g_alarm_config_field == 0) {
            g_alarm_config_field = 1;
        } else {
            g_alarm_enabled = 1;
            g_mode = MODE_ALARM;
            for (i = 0; i < 3; i++) {
                display_set_blink(DISP_BLINK_ALL);
                delay_cycles(400000);
                display_clear_blink();
                delay_cycles(400000);
            }
            display_write(g_alarm_hours/10,   g_alarm_hours%10,
                          g_alarm_minutes/10, g_alarm_minutes%10);
        }
        return;
    }

    display_write(g_alarm_hours/10,   g_alarm_hours%10,
                  g_alarm_minutes/10, g_alarm_minutes%10);
    display_set_blink(g_alarm_config_field == 0 ? DISP_BLINK_HOURS
                                                : DISP_BLINK_MINS);
    update_leds();
    delay_cycles(80000);
}

// ============================================================
// main
// ============================================================
int main(void) {
    init_platform();

    // Configurar direcciones GPIO
    GPIO_TRI  = 0x0F;    // canal 1: 4 bits entrada (botones)
    GPIO2_TRI = 0x0000;  // canal 2: salida (LEDs)

    // Inicializar display
    display_enable();

    // Inicializar RTC en 12:00:00
    rtc_set_time(12, 0);

    // Indicación visual de arranque
    *leds = 0xFFFF;
    sleep(1);
    // Test directo: forzar PWM a 2kHz independiente de la lógica de alarma
    // buzzer_start(2000);
    // sleep(3);   // 3 segundos de buzzer#include "platform.h"
#include "xparameters.h"
#include "xil_io.h"
#include <unistd.h>
#include "rtc_driver.h"
#include "display_driver.h"

// ============================================================
// GPIO — punteros volátiles
// Canal 1 (0x40000000): botones  — 4 bits entrada
// Canal 2 (0x40000008): LEDs     — 16 bits salida
// ============================================================
volatile unsigned int *btn  = (unsigned int *)0x40000000;
volatile unsigned int *leds = (unsigned int *)0x40000008;

// Registros de dirección del GPIO (TRI: 1=entrada, 0=salida)
#define GPIO_TRI    (*(volatile unsigned int *)0x40000004)
#define GPIO2_TRI   (*(volatile unsigned int *)0x4000000C)

// ============================================================
// Buzzer — AXI Timer en modo PWM (salida pwm0_0)
// Timer 0 controla el período, Timer 1 el ciclo de trabajo
// ============================================================
#define TIMER_BASE  XPAR_AXI_TIMER_0_BASEADDR
#define TCSR0       (TIMER_BASE + 0x00)
#define TLR0        (TIMER_BASE + 0x04)
#define TCSR1       (TIMER_BASE + 0x10)
#define TLR1        (TIMER_BASE + 0x14)
#define TIMER_CLK   100000000U

static void buzzer_start(unsigned int freq_hz) {
    unsigned int period = TIMER_CLK / freq_hz;
    unsigned int high   = period / 2;

    Xil_Out32(TLR0, period - 2);
    Xil_Out32(TLR1, high - 2);

    // LOAD phase — Timer0: PWMA(9)|GENT(2)|UDT(1)|LOAD(5)|ARHT(4) = 0x236
    //              Timer1: GENT(2)|UDT(1)|LOAD(5)|ARHT(4)         = 0x036 (no PWMA)
    Xil_Out32(TCSR0, 0x00000236U);
    Xil_Out32(TCSR1, 0x00000036U);

    // RUN phase — Timer1 first, then Timer0
    Xil_Out32(TCSR1, 0x00000096U);  // GENT|UDT|ENT|ARHT
    Xil_Out32(TCSR0, 0x00000296U);  // PWMA|GENT|UDT|ENT|ARHT
}

static void buzzer_stop(void) {
    Xil_Out32(TCSR0, 0x00000000U);
    Xil_Out32(TCSR1, 0x00000000U);
}

// ============================================================
// Modos
// ============================================================
#define MODE_CLOCK      0
#define MODE_STOPWATCH  1
#define MODE_ALARM      2
#define MODE_SET_ALARM  3

int g_mode = MODE_CLOCK;

// ============================================================
// Estado global
// g_hours/g_minutes/g_seconds eliminados — el RTC los provee
// ============================================================

// Cronómetro (sigue siendo por software)
int g_sw_seconds      = 0;
int g_sw_centiseconds = 0;
int g_sw_running      = 0;

// Alarma
int g_alarm_hours        = 6;
int g_alarm_minutes      = 0;
int g_alarm_enabled      = 0;
int g_alarm_active       = 0;
int g_alarm_seconds_cnt  = 0;
int g_alarm_config_field = 0;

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
// LEDs — usa segundos del RTC para parpadeo de 1Hz
// ============================================================
static void update_leds(void) {
    unsigned int ss = rtc_get_seconds();

    if (g_alarm_active) {
        *leds = (ss % 2 == 0) ? 0xFFFFU : 0x0000U;
        return;
    }
    if (g_mode == MODE_CLOCK) {
        unsigned int l = 0x0002U;
        if (ss % 2 == 0)     l |= 0x0001U;
        if (g_alarm_enabled) l |= 0x0004U;
        *leds = l;
    } else if (g_mode == MODE_STOPWATCH) {
        *leds = g_sw_running ? 0x000CU : 0x0004U;
    } else {
        unsigned int l = 0x0008U;
        if (g_alarm_enabled) l |= 0x0004U;
        *leds = l;
    }
}

// ============================================================
// Verificación de alarma — se llama al detectar cambio de segundo
// ============================================================
static void check_alarm(void) {
    if (!g_alarm_enabled || g_alarm_active) return;
    if (rtc_get_hours()   == (unsigned int)g_alarm_hours   &&
        rtc_get_minutes() == (unsigned int)g_alarm_minutes &&
        rtc_get_seconds() == 0) {
        g_alarm_active      = 1;
        g_alarm_seconds_cnt = 0;
        buzzer_start(5000); // 5 kHz
    }
}

// ============================================================
// Modo Reloj
// ============================================================
static void run_clock_mode(void) {
    int i;
    unsigned int b = *btn & 0xF;
    unsigned int hh, mm;

    // btn[0] = incrementar horas
    if (b & 0x01) {
        wait_release(0x01);
        hh = (rtc_get_hours() + 1) % 24;
        mm = rtc_get_minutes();
        rtc_set_time(hh, mm);
        display_write(hh/10, hh%10, mm/10, mm%10);
        return;
    }

    // btn[3] = incrementar minutos
    if (b & 0x08) {
        wait_release(0x08);
        hh = rtc_get_hours();
        mm = (rtc_get_minutes() + 1) % 60;
        rtc_set_time(hh, mm);
        display_write(hh/10, hh%10, mm/10, mm%10);
        return;
    }

    // btn[2] = SET — parpadeo de confirmación
    if (b & 0x04) {
        wait_release(0x04);
        for (i = 0; i < 3; i++) {
            display_set_blink(DISP_BLINK_ALL);
            delay_cycles(400000);
            display_clear_blink();
            delay_cycles(400000);
        }
        hh = rtc_get_hours(); mm = rtc_get_minutes();
        display_write(hh/10, hh%10, mm/10, mm%10);
        return;
    }

    // Visualización normal — RTC es la fuente de verdad
    hh = rtc_get_hours(); mm = rtc_get_minutes();
    display_write(hh/10, hh%10, mm/10, mm%10);
    display_clear_blink();
    update_leds();

    // Esperar ~1 segundo muestreando botones cada 80000 ciclos
    for (i = 0; i < 100; i++) {
        delay_cycles(80000);
        if (*btn & 0xF) return;
    }
}

// ============================================================
// Modo Cronómetro
// ============================================================
static void run_stopwatch_mode(void) {
    unsigned int b = *btn & 0xF;

    if (b & 0x01) { wait_release(0x01); g_sw_running = 1; return; }
    if (b & 0x08) { wait_release(0x08); g_sw_running = 0; return; }
    if (b & 0x04) {
        wait_release(0x04);
        g_sw_running = 0; g_sw_seconds = 0; g_sw_centiseconds = 0;
        display_write(0, 0, 0, 0);
        return;
    }

    display_write(g_sw_seconds/10,      g_sw_seconds%10,
                  g_sw_centiseconds/10, g_sw_centiseconds%10);
    display_clear_blink();
    update_leds();
    delay_cycles(80000); // base de tiempo ~1 centésima (aprox.)

    if (g_sw_running) {
        g_sw_centiseconds++;
        if (g_sw_centiseconds >= 100) {
            g_sw_centiseconds = 0;
            g_sw_seconds++;
            if (g_sw_seconds >= 100) {
                g_sw_seconds = 99; g_sw_centiseconds = 99;
                g_sw_running = 0;
            }
        }
    }
}

// ============================================================
// Modo Alarma
// ============================================================
static void run_alarm_mode(void) {
    unsigned int b = *btn & 0xF;

    if (b & 0x04) {
        wait_release(0x04);
        g_mode = MODE_SET_ALARM;
        g_alarm_config_field = 0;
        return;
    }
    if (b & 0x01) {
        wait_release(0x01);
        g_alarm_enabled = !g_alarm_enabled;
        return;
    }

    display_write(g_alarm_hours/10,   g_alarm_hours%10,
                  g_alarm_minutes/10, g_alarm_minutes%10);
    display_set_blink(g_alarm_enabled ? DISP_BLINK_NONE : DISP_BLINK_ALL);
    update_leds();
    delay_cycles(80000);
}

// ============================================================
// Modo Configuración de Alarma
// ============================================================
static void run_set_alarm_mode(void) {
    int i;
    unsigned int b = *btn & 0xF;

    // btn[1] = cancelar
    if (b & 0x02) {
        wait_release(0x02);
        g_mode = MODE_ALARM;
        return;
    }
    // btn[0] = +1 al campo activo
    if (b & 0x01) {
        wait_release(0x01);
        if (g_alarm_config_field == 0)
            g_alarm_hours   = (g_alarm_hours   + 1) % 24;
        else
            g_alarm_minutes = (g_alarm_minutes + 1) % 60;
        return;
    }
    // btn[3] = -1 al campo activo
    if (b & 0x08) {
        wait_release(0x08);
        if (g_alarm_config_field == 0)
            g_alarm_hours   = (g_alarm_hours   + 23) % 24;
        else
            g_alarm_minutes = (g_alarm_minutes + 59) % 60;
        return;
    }
    // btn[2] = avanzar campo / confirmar
    if (b & 0x04) {
        wait_release(0x04);
        if (g_alarm_config_field == 0) {
            g_alarm_config_field = 1;
        } else {
            g_alarm_enabled = 1;
            g_mode = MODE_ALARM;
            for (i = 0; i < 3; i++) {
                display_set_blink(DISP_BLINK_ALL);
                delay_cycles(400000);
                display_clear_blink();
                delay_cycles(400000);
            }
            display_write(g_alarm_hours/10,   g_alarm_hours%10,
                          g_alarm_minutes/10, g_alarm_minutes%10);
        }
        return;
    }

    display_write(g_alarm_hours/10,   g_alarm_hours%10,
                  g_alarm_minutes/10, g_alarm_minutes%10);
    display_set_blink(g_alarm_config_field == 0 ? DISP_BLINK_HOURS
                                                : DISP_BLINK_MINS);
    update_leds();
    delay_cycles(80000);
}

// ============================================================
// main
// ============================================================
int main(void) {
    init_platform();

    // Configurar direcciones GPIO
    GPIO_TRI  = 0x0F;    // canal 1: 4 bits entrada (botones)
    GPIO2_TRI = 0x0000;  // canal 2: salida (LEDs)

    // Inicializar display
    display_enable();

    // Inicializar RTC en 12:00:00
    rtc_set_time(12, 0);

    // Indicación visual de arranque
    *leds = 0xFFFF;
    sleep(1);
    // Test directo: forzar PWM a 2kHz independiente de la lógica de alarma
    // buzzer_start(2000);
    // sleep(3);   // 3 segundos de buzzer
    // buzzer_stop();
    *leds = 0x0000;

    display_write(1, 2, 0, 0);

    int prev_mode_btn = 0;
    unsigned int last_ss = 0xFF;

    while (1) {
        unsigned int b = *btn & 0xF;

        // Detección de cambio de segundo: disparar alarma y auto-cancelar a los 60s
        {
            unsigned int ss = rtc_get_seconds();
            if (ss != last_ss) {
                last_ss = ss;
                check_alarm();
                if (g_alarm_active) {
                    g_alarm_seconds_cnt++;
                    if (g_alarm_seconds_cnt >= 60) {
                        g_alarm_active      = 0;
                        g_alarm_seconds_cnt = 0;
                        buzzer_stop();
                    }
                }
            }
        }

        // Alarma activa: cualquier botón la cancela (cualquier modo)
        if (g_alarm_active && b) {
            wait_release(b);
            g_alarm_active      = 0;
            g_alarm_seconds_cnt = 0;
            buzzer_stop();
            b = 0;
        }

        // btn[1] = cambio de modo (excepto dentro de MODE_SET_ALARM)
        if (g_mode != MODE_SET_ALARM) {
            int mode_btn_now = (b & 0x02) ? 1 : 0;
            if (mode_btn_now && !prev_mode_btn) {
                wait_release(0x02);

                if (g_mode == MODE_CLOCK)
                    g_mode = MODE_STOPWATCH;
                else if (g_mode == MODE_STOPWATCH)
                    g_mode = MODE_ALARM;
                else
                    g_mode = MODE_CLOCK;

                *leds = 0xFFFF;
                delay_cycles(400000);
                *leds = 0x0000;

                unsigned int hh = rtc_get_hours();
                unsigned int mm = rtc_get_minutes();
                if (g_mode == MODE_CLOCK)
                    display_write(hh/10, hh%10, mm/10, mm%10);
                else if (g_mode == MODE_STOPWATCH)
                    display_write(g_sw_seconds/10,      g_sw_seconds%10,
                                  g_sw_centiseconds/10, g_sw_centiseconds%10);
                else
                    display_write(g_alarm_hours/10,   g_alarm_hours%10,
                                  g_alarm_minutes/10, g_alarm_minutes%10);
            }
            prev_mode_btn = mode_btn_now;
        }

        switch (g_mode) {
            case MODE_CLOCK:     run_clock_mode();     break;
            case MODE_STOPWATCH: run_stopwatch_mode(); break;
            case MODE_ALARM:     run_alarm_mode();     break;
            case MODE_SET_ALARM: run_set_alarm_mode(); break;
        }
    }

    cleanup_platform();
    return 0;
}
    // buzzer_stop();
    *leds = 0x0000;

    display_write(1, 2, 0, 0);

    int prev_mode_btn = 0;
    unsigned int last_ss = 0xFF;

    while (1) {
        unsigned int b = *btn & 0xF;

        // Detección de cambio de segundo: disparar alarma y auto-cancelar a los 60s
        {
            unsigned int ss = rtc_get_seconds();
            if (ss != last_ss) {
                last_ss = ss;
                check_alarm();
                if (g_alarm_active) {
                    g_alarm_seconds_cnt++;
                    if (g_alarm_seconds_cnt >= 60) {
                        g_alarm_active      = 0;
                        g_alarm_seconds_cnt = 0;
                        buzzer_stop();
                    }
                }
            }
        }

        // Alarma activa: cualquier botón la cancela (cualquier modo)
        if (g_alarm_active && b) {
            wait_release(b);
            g_alarm_active      = 0;
            g_alarm_seconds_cnt = 0;
            buzzer_stop();
            b = 0;
        }

        // btn[1] = cambio de modo (excepto dentro de MODE_SET_ALARM)
        if (g_mode != MODE_SET_ALARM) {
            int mode_btn_now = (b & 0x02) ? 1 : 0;
            if (mode_btn_now && !prev_mode_btn) {
                wait_release(0x02);

                if (g_mode == MODE_CLOCK)
                    g_mode = MODE_STOPWATCH;
                else if (g_mode == MODE_STOPWATCH)
                    g_mode = MODE_ALARM;
                else
                    g_mode = MODE_CLOCK;

                *leds = 0xFFFF;
                delay_cycles(400000);
                *leds = 0x0000;

                unsigned int hh = rtc_get_hours();
                unsigned int mm = rtc_get_minutes();
                if (g_mode == MODE_CLOCK)
                    display_write(hh/10, hh%10, mm/10, mm%10);
                else if (g_mode == MODE_STOPWATCH)
                    display_write(g_sw_seconds/10,      g_sw_seconds%10,
                                  g_sw_centiseconds/10, g_sw_centiseconds%10);
                else
                    display_write(g_alarm_hours/10,   g_alarm_hours%10,
                                  g_alarm_minutes/10, g_alarm_minutes%10);
            }
            prev_mode_btn = mode_btn_now;
        }

        switch (g_mode) {
            case MODE_CLOCK:     run_clock_mode();     break;
            case MODE_STOPWATCH: run_stopwatch_mode(); break;
            case MODE_ALARM:     run_alarm_mode();     break;
            case MODE_SET_ALARM: run_set_alarm_mode(); break;
        }
    }

    cleanup_platform();
    return 0;
}