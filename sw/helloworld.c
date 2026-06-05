#include "platform.h"
#include "xparameters.h"
#include "xil_io.h"
#include <unistd.h>

#define DISPLAY_BASEADDR  XPAR_DISPLAY_CONTROLLER_S_0_BASEADDR
#define DISPLAY_DIGITS    0x00
#define DISPLAY_CTRL      0x04
#define DISPLAY_WRITE(reg, val) Xil_Out32(DISPLAY_BASEADDR + (reg), (val))

// GPIO
volatile int *btn  = (int *)0x40000000;
volatile int *leds = (int *)0x40000008;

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
// ============================================================

// Reloj
int g_hours   = 12;
int g_minutes = 0;
int g_seconds = 0;

// Cronómetro
int g_sw_seconds      = 0;
int g_sw_centiseconds = 0;
int g_sw_running      = 0;

// Alarma
int g_alarm_hours        = 6;
int g_alarm_minutes      = 0;
int g_alarm_enabled      = 0;
int g_alarm_active       = 0;
int g_alarm_seconds      = 0;
int g_alarm_config_field = 0; 


// Display
static void display_show(int d3, int d2, int d1, int d0) {
    u32 val = ((d3 & 0xF) << 12) |
              ((d2 & 0xF) << 8)  |
              ((d1 & 0xF) << 4)  |
              ((d0 & 0xF));
    DISPLAY_WRITE(DISPLAY_DIGITS, val);
}

static void display_set_blink(int blink_mask) {
    u32 ctrl = 0x00000001 | ((blink_mask & 0xF) << 4);
    DISPLAY_WRITE(DISPLAY_CTRL, ctrl);
}

// Muestra HH:MM de la alarma
static void display_show_alarm_time(void) {
    display_show(g_alarm_hours / 10, g_alarm_hours % 10,
                 g_alarm_minutes / 10, g_alarm_minutes % 10);
}


// Delays
static void delay_cycles(int cycles) {
    int i;
    for (i = 0; i < cycles; i++) asm volatile("nop");
}

static void wait_release(int mask) {
    while (*btn & mask) {
        delay_cycles(10000);
    }
    delay_cycles(200000);
}


// Buzzer 
static void buzzer_beep(int duration_ms) {
    int i, j;
    int half_period = 4000;
    int cycles = (duration_ms * 80000) / (half_period * 2);
    for (i = 0; i < cycles; i++) {
        // *buzzer_gpio = 1;
        for (j = 0; j < half_period; j++) asm volatile("nop");
        // *buzzer_gpio = 0;
        for (j = 0; j < half_period; j++) asm volatile("nop");
    }
}

static void buzzer_off(void) {
    // *buzzer_gpio = 0;
}

// LEDs

static void update_leds(void) {
    if (g_alarm_active) {
        if (g_seconds % 2 == 0)
            *leds = 0xFFFF;
        else
            *leds = 0x0000;
        return;
    }

    if (g_mode == MODE_CLOCK) {
        u32 l = 0x0002;
        if (g_seconds % 2 == 0) l |= 0x0001;
        if (g_alarm_enabled)    l |= 0x0004;
        *leds = l;
    } else if (g_mode == MODE_STOPWATCH) {
        *leds = g_sw_running ? 0x000C : 0x0004;
    } else if (g_mode == MODE_ALARM || g_mode == MODE_SET_ALARM) {
        u32 l = 0x0008;
        if (g_alarm_enabled) l |= 0x0004;
        *leds = l;
    }
}


// Verificar alarma — llamar cada segundo

static void check_alarm(void) {
    if (!g_alarm_enabled || g_alarm_active) return;
    if (g_hours   == g_alarm_hours   &&
        g_minutes == g_alarm_minutes &&
        g_seconds == 0) {
        g_alarm_active  = 1;
        g_alarm_seconds = 0;
    }
}

// Modo Reloj

static void run_clock_mode(void) {
    int i;
    int b = *btn;

    // Alarma activa: cualquier botón la cancela
    if (g_alarm_active) {
        if (b) {
            wait_release(b & 0x0F);
            g_alarm_active  = 0;
            g_alarm_seconds = 0;
            buzzer_off();
        }
        display_show(g_hours / 10, g_hours % 10,
                     g_minutes / 10, g_minutes % 10);
        update_leds();
        delay_cycles(80000);
        return;
    }

    // T18 (btn[0]) = Aumenta las horas
    if (b & 0x01) {
        wait_release(0x01);
        g_hours = (g_hours + 1) % 24;
        g_seconds = 0;
        display_show(g_hours / 10, g_hours % 10,
                     g_minutes / 10, g_minutes % 10);
        return;
    }

    // U17 (btn[3]) = Aumenta los minutos
    if (b & 0x08) {
        wait_release(0x08);
        g_minutes = (g_minutes + 1) % 60;
        g_seconds = 0;
        display_show(g_hours / 10, g_hours % 10,
                     g_minutes / 10, g_minutes % 10);
        return;
    }

    // T17 (btn[2]) = SET — parpadeo de confirmación
    if (b & 0x04) {
        wait_release(0x04);
        for (i = 0; i < 3; i++) {
            display_set_blink(0xF);
            delay_cycles(400000);
            display_set_blink(0);
            delay_cycles(400000);
        }
        display_show(g_hours / 10, g_hours % 10,
                     g_minutes / 10, g_minutes % 10);
        return;
    }

    // Mostrar hora y contar tiempo
    display_show(g_hours / 10, g_hours % 10,
                 g_minutes / 10, g_minutes % 10);
    display_set_blink(0);
    update_leds();

    for (i = 0; i < 100; i++) {
        delay_cycles(80000);
        b = *btn;
        if (b) return;
    }

    g_seconds++;
    check_alarm();

    if (g_seconds >= 60) {
        g_seconds = 0;
        g_minutes++;
        if (g_minutes >= 60) {
            g_minutes = 0;
            g_hours++;
            if (g_hours >= 24) g_hours = 0;
        }
    }

    if (g_alarm_active) {
        buzzer_beep(500);
        g_alarm_seconds++;
        if (g_alarm_seconds >= 60) {
            g_alarm_active  = 0;
            g_alarm_seconds = 0;
            buzzer_off();
        }
    }
}


// Modo Cronómetro
static void run_stopwatch_mode(void) {
    int b = *btn;

    if (b & 0x01) { wait_release(0x01); g_sw_running = 1; return; }
    if (b & 0x08) { wait_release(0x08); g_sw_running = 0; return; }
    if (b & 0x04) {
        wait_release(0x04);
        g_sw_running = 0; g_sw_seconds = 0; g_sw_centiseconds = 0;
        display_show(0, 0, 0, 0);
        return;
    }

    display_show(g_sw_seconds / 10, g_sw_seconds % 10,
                 g_sw_centiseconds / 10, g_sw_centiseconds % 10);
    display_set_blink(0);
    update_leds();
    delay_cycles(80000);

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


// Modo Alarma — visualización HH:MM
// T18 = toggle ON/OFF
// T17 = entrar a configurar
// W19 = cambiar modo 
static void run_alarm_mode(void) {
    int b = *btn;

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

    // Mostrar HH:MM de la alarma
    display_show_alarm_time();
    // Parpadear todo si está deshabilitada
    display_set_blink(g_alarm_enabled ? 0 : 0xF);
    update_leds();
    delay_cycles(80000);
}


// Modo Configuración de Alarma
// Campo 0 (horas):   parpadean dígitos 3,2 → blink 0xC
// Campo 1 (minutos): parpadean dígitos 1,0 → blink 0x3
//
// T18 (btn[0]) = +1 al campo activo
// U17 (btn[3]) = -1 al campo activo
// T17 (btn[2]) = avanzar a minutos / confirmar y guardar
// W19 (btn[1]) = cancelar → volver a modo alarma

static void run_set_alarm_mode(void) {
    int i;
    int b = *btn;

    // W19 = cancelar
    if (b & 0x02) {
        wait_release(0x02);
        g_mode = MODE_ALARM;
        return;
    }

    // T18 = +1 al campo activo
    if (b & 0x01) {
        wait_release(0x01);
        if (g_alarm_config_field == 0)
            g_alarm_hours = (g_alarm_hours + 1) % 24;
        else
            g_alarm_minutes = (g_alarm_minutes + 1) % 60;
        return;
    }

    // U17 = -1 al campo activo
    if (b & 0x08) {
        wait_release(0x08);
        if (g_alarm_config_field == 0)
            g_alarm_hours = (g_alarm_hours + 23) % 24;
        else
            g_alarm_minutes = (g_alarm_minutes + 59) % 60;
        return;
    }

    // T17 = avanzar campo / confirmar
    if (b & 0x04) {
        wait_release(0x04);
        if (g_alarm_config_field == 0) {
            // Pasar a configurar minutos
            g_alarm_config_field = 1;
        } else {
            // Confirmar — habilitar alarma y salir
            g_alarm_enabled = 1;
            g_mode = MODE_ALARM;
            for (i = 0; i < 3; i++) {
                display_set_blink(0xF);
                delay_cycles(400000);
                display_set_blink(0);
                delay_cycles(400000);
            }
            display_show_alarm_time();
        }
        return;
    }

    // Mostrar HH:MM de alarma con campo activo parpadeando
    display_show_alarm_time();
    // horas → parpadean dígitos izquierdos (3,2) → 0xC
    // minutos → parpadean dígitos derechos (1,0) → 0x3
    display_set_blink(g_alarm_config_field == 0 ? 0xC : 0x3);
    update_leds();
    delay_cycles(80000);
}

// main

int main(void) {
    init_platform();

    DISPLAY_WRITE(DISPLAY_CTRL, 0x00000001);

    *leds = 0xFFFF;
    sleep(1);
    *leds = 0x0000;

    display_show(g_hours / 10, g_hours % 10,
                 g_minutes / 10, g_minutes % 10);

    int prev_mode_btn = 0;

    while (1) {
        int b = *btn;

        // W19 (btn[1]) = cambio de modo
        // No aplica dentro de MODE_SET_ALARM (W19 cancela ahí)
        if (g_mode != MODE_SET_ALARM) {
            int mode_btn_now = (b & 0x02) ? 1 : 0;
            if (mode_btn_now && !prev_mode_btn) {
                wait_release(0x02);

                if (g_mode == MODE_CLOCK)
                    g_mode = MODE_STOPWATCH;
                else if (g_mode == MODE_STOPWATCH)
                    g_mode = MODE_ALARM;
                else if (g_mode == MODE_ALARM)
                    g_mode = MODE_CLOCK;

                *leds = 0xFFFF;
                delay_cycles(400000);
                *leds = 0x0000;

                if (g_mode == MODE_CLOCK)
                    display_show(g_hours / 10, g_hours % 10,
                                 g_minutes / 10, g_minutes % 10);
                else if (g_mode == MODE_STOPWATCH)
                    display_show(g_sw_seconds / 10, g_sw_seconds % 10,
                                 g_sw_centiseconds / 10, g_sw_centiseconds % 10);
                else if (g_mode == MODE_ALARM)
                    display_show_alarm_time();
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