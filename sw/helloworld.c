#include "platform.h"
#include "xparameters.h"   
#include "xil_io.h"        
#include <unistd.h>        
#include "rtc_driver.h"    // driver del RTC personalizado
#include "display_driver.h"// driver del Display Controller personalizado

// Punteros a los registros GPIO mapeados en memoria.
// Canal 1 (btn): lectura de 4 botones
// Canal 2 (leds): escritura de LEDs
volatile unsigned int *btn  = (unsigned int *)0x40000000;
volatile unsigned int *leds = (unsigned int *)0x40000008;

// Registros de dirección (TRI) de los canales GPIO.
// Un bit en 1 = entrada, bit en 0 = salida.
#define GPIO_TRI    (*(volatile unsigned int *)0x40000004)
#define GPIO2_TRI   (*(volatile unsigned int *)0x4000000C)

// El buzzer se controla con el AXI Timer en modo PWM de dos contadores:
// Timer 0 define el período total de la onda, Timer 1 el tiempo en alto.
#define TIMER_BASE  XPAR_AXI_TIMER_0_BASEADDR
#define TCSR0       (TIMER_BASE + 0x00)  // registro de control/estado timer 0
#define TLR0        (TIMER_BASE + 0x04)  // registro de carga timer 0
#define TCSR1       (TIMER_BASE + 0x10)  // registro de control/estado timer 1
#define TLR1        (TIMER_BASE + 0x14)  // registro de carga timer 1
#define TIMER_CLK   100000000U           // 100 MHz — frecuencia del sistema

// Arranca el buzzer a la frecuencia indicada.
// Calcula período y ciclo de trabajo 50% a partir del reloj del sistema.
static void buzzer_start(unsigned int freq_hz) {
    unsigned int period = TIMER_CLK / freq_hz; // ciclos por período completo
    unsigned int high   = period / 2;          // ciclos en alto (50% duty)

    // Cargar los valores en los registros de precarga
    Xil_Out32(TLR0, period - 2);
    Xil_Out32(TLR1, high - 2);

    // Fase LOAD: transfiere TLR al contador interno
    Xil_Out32(TCSR0, 0x00000236U);
    Xil_Out32(TCSR1, 0x00000036U);

    // Fase RUN: habilita PWM en ambos timers (timer 1 primero, luego timer 0)
    Xil_Out32(TCSR1, 0x00000096U);
    Xil_Out32(TCSR0, 0x00000296U);
}

// Detiene el buzzer escribiendo cero en ambos registros de control.
static void buzzer_stop(void) {
    Xil_Out32(TCSR0, 0x00000000U);
    Xil_Out32(TCSR1, 0x00000000U);
}

// Modos de operación del sistema
#define MODE_CLOCK      0  // muestra hora HH:MM
#define MODE_STOPWATCH  1  // cronómetro SS.CC
#define MODE_ALARM      2  // visualización y habilitación de alarma
#define MODE_SET_ALARM  3  // configuración de hora de alarma

int g_mode = MODE_CLOCK; // modo activo al arrancar

// Estado del cronómetro
int g_sw_seconds      = 0;
int g_sw_centiseconds = 0;
int g_sw_running      = 0; // 1 = corriendo, 0 = pausado

// Estado de la alarma
int g_alarm_hours        = 6;  // hora configurada por defecto
int g_alarm_minutes      = 0;
int g_alarm_enabled      = 0;  // 1 = alarma activa en el próximo disparo
int g_alarm_active       = 0;  // 1 = alarma sonando ahora mismo
int g_alarm_seconds_cnt  = 0;  // contador para auto-cancelar a los 60s
int g_alarm_config_field = 0;  // 0 = editando horas, 1 = editando minutos

// Retardo bloqueante por ciclos de CPU 
// Se usa donde no se necesita precisión temporal exacta.
static void delay_cycles(int n) {
    volatile int i;
    for (i = 0; i < n; i++) asm volatile("nop");
}

// Espera a que se suelte el botón indicado y agrega un pequeño debounce.
// Evita que una sola pulsación se detecte múltiples veces.
static void wait_release(unsigned int mask) {
    while (*btn & mask) delay_cycles(10000);
    delay_cycles(200000); // debounce adicional tras soltar
}

// Actualiza los LEDs según el modo y estado del sistema.
// Los LEDs comunican al usuario el estado sin usar el display.
static void update_leds(void) {
    unsigned int ss = rtc_get_seconds();

    // Si la alarma está sonando, todos los LEDs parpadean a 1 Hz
    if (g_alarm_active) {
        *leds = (ss % 2 == 0) ? 0xFFFFU : 0x0000U;
        return;
    }

    if (g_mode == MODE_CLOCK) {
        unsigned int l = 0x0002U;            // LED fijo indicando modo reloj
        if (ss % 2 == 0)     l |= 0x0001U;  // LED parpadeante de segundos
        if (g_alarm_enabled) l |= 0x0004U;  // LED indicando alarma habilitada
        *leds = l;
    } else if (g_mode == MODE_STOPWATCH) {
        // Un patrón diferente según si el cronómetro está corriendo o no
        *leds = g_sw_running ? 0x000CU : 0x0004U;
    } else {
        unsigned int l = 0x0008U;            // LED indicando modo alarma
        if (g_alarm_enabled) l |= 0x0004U;
        *leds = l;
    }
}

// Compara la hora del RTC con la hora de alarma configurada.
// Solo dispara si la alarma está habilitada y no está ya activa.
static void check_alarm(void) {
    if (!g_alarm_enabled || g_alarm_active) return;

    if (rtc_get_hours()   == (unsigned int)g_alarm_hours   &&
        rtc_get_minutes() == (unsigned int)g_alarm_minutes &&
        rtc_get_seconds() == 0) {
        g_alarm_active      = 1;
        g_alarm_seconds_cnt = 0;
        buzzer_start(5000); // tono de 5 kHz
    }
}

// Lógica del modo reloj:
// btn[0] sube horas, btn[3] sube minutos, btn[2] confirma con parpadeo.
static void run_clock_mode(void) {
    int i;
    unsigned int b = *btn & 0xF;
    unsigned int hh, mm;

    if (b & 0x01) {
        wait_release(0x01);
        hh = (rtc_get_hours() + 1) % 24;
        mm = rtc_get_minutes();
        rtc_set_time(hh, mm);
        display_write(hh/10, hh%10, mm/10, mm%10);
        return;
    }

    if (b & 0x08) {
        wait_release(0x08);
        hh = rtc_get_hours();
        mm = (rtc_get_minutes() + 1) % 60;
        rtc_set_time(hh, mm);
        display_write(hh/10, hh%10, mm/10, mm%10);
        return;
    }

    // Botón SET: parpadeo visual de confirmación (ocurre 3 veces)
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

    // Sin botón pulsado: actualizar display y esperar hasta 100 iteraciones
    // o hasta que se presione un botón
    hh = rtc_get_hours(); mm = rtc_get_minutes();
    display_write(hh/10, hh%10, mm/10, mm%10);
    display_clear_blink();
    update_leds();

    for (i = 0; i < 100; i++) {
        delay_cycles(80000);
        if (*btn & 0xF) return; // salir rápido si hay botón
    }
}

// Lógica del cronómetro:
// btn[0]=start, btn[3]=stop, btn[2]=reset.
// El avance del tiempo se hace incrementando centésimas manualmente
// con un retardo calibrado de aprox. 10ms por iteración.
static void run_stopwatch_mode(void) {
    unsigned int b = *btn & 0xF;

    if (b & 0x01) { wait_release(0x01); g_sw_running = 1; return; }
    if (b & 0x08) { wait_release(0x08); g_sw_running = 0; return; }
    if (b & 0x04) {
        wait_release(0x04);
        g_sw_running = 0;
        g_sw_seconds = 0;
        g_sw_centiseconds = 0;
        display_write(0, 0, 0, 0);
        return;
    }

    display_write(g_sw_seconds/10,      g_sw_seconds%10,
                  g_sw_centiseconds/10, g_sw_centiseconds%10);
    display_clear_blink();
    update_leds();
    delay_cycles(80000); // 10ms, define la resolución de centésimas

    if (g_sw_running) {
        g_sw_centiseconds++;
        if (g_sw_centiseconds >= 100) {
            g_sw_centiseconds = 0;
            g_sw_seconds++;
            // Límite de display: congelar en 99.99
            if (g_sw_seconds >= 100) {
                g_sw_seconds      = 99;
                g_sw_centiseconds = 99;
                g_sw_running      = 0;
            }
        }
    }
}

// Lógica del modo alarma (visualización):
// btn[2] entra a configuración, btn[0] habilita/deshabilita la alarma.
// Los dígitos parpadean si la alarma está deshabilitada como indicación visual.
static void run_alarm_mode(void) {
    unsigned int b = *btn & 0xF;

    if (b & 0x04) {
        wait_release(0x04);
        g_mode = MODE_SET_ALARM;
        g_alarm_config_field = 0; // empezar editando horas
        return;
    }
    if (b & 0x01) {
        wait_release(0x01);
        g_alarm_enabled = !g_alarm_enabled; // toggle
        return;
    }

    display_write(g_alarm_hours/10,   g_alarm_hours%10,
                  g_alarm_minutes/10, g_alarm_minutes%10);
    // Parpadeo total si deshabilitada, sin parpadeo si habilitada
    display_set_blink(g_alarm_enabled ? DISP_BLINK_NONE : DISP_BLINK_ALL);
    update_leds();
    delay_cycles(80000);
}

// Lógica de configuración de alarma:
// btn[0]=+1, btn[3]=-1 al campo activo (horas o minutos).
// btn[2] avanza al siguiente campo o confirma y activa la alarma.
// btn[1] cancela y vuelve al modo alarma sin guardar.
static void run_set_alarm_mode(void) {
    int i;
    unsigned int b = *btn & 0xF;

    if (b & 0x02) {
        wait_release(0x02);
        g_mode = MODE_ALARM; // cancelar sin guardar
        return;
    }

    if (b & 0x01) {
        wait_release(0x01);
        if (g_alarm_config_field == 0)
            g_alarm_hours   = (g_alarm_hours   + 1)  % 24;
        else
            g_alarm_minutes = (g_alarm_minutes + 1)  % 60;
        return;
    }

    if (b & 0x08) {
        wait_release(0x08);
        // Suma 23 o 59 equivale a restar 1 con aritmética modular
        if (g_alarm_config_field == 0)
            g_alarm_hours   = (g_alarm_hours   + 23) % 24;
        else
            g_alarm_minutes = (g_alarm_minutes + 59) % 60;
        return;
    }

    if (b & 0x04) {
        wait_release(0x04);
        if (g_alarm_config_field == 0) {
            g_alarm_config_field = 1; // pasar a editar minutos
        } else {
            // Confirmar: activar alarma y volver al modo de visualización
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

    // Sin botón: mostrar hora de alarma con el campo activo parpadeando
    display_write(g_alarm_hours/10,   g_alarm_hours%10,
                  g_alarm_minutes/10, g_alarm_minutes%10);
    display_set_blink(g_alarm_config_field == 0 ? DISP_BLINK_HOURS
                                                : DISP_BLINK_MINS);
    update_leds();
    delay_cycles(80000);
}

int main(void) {
    init_platform();

    // btn como entrada (0xF = 4 bits en 1), leds como salida (todo en 0)
    GPIO_TRI  = 0x0F;
    GPIO2_TRI = 0x0000;

    display_enable();
    rtc_set_time(12, 0); // hora inicial 12:00

    // Indicación visual de arranque: todos los LEDs encendidos 1 segundo
    *leds = 0xFFFF;
    sleep(1);
    *leds = 0x0000;

    display_write(1, 2, 0, 0); // mostrar 12:00 mientras arranca el loop

    int prev_mode_btn = 0;       // estado anterior de btn[1] para detección de flanco
    unsigned int last_ss = 0xFF; // valor imposible para forzar comparación en primer ciclo

    while (1) {
        unsigned int b = *btn & 0xF;

        // Detección de flanco de segundo: ejecutar check_alarm y auto-cancelar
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

        // Si la alarma está sonando, cualquier botón la cancela
        if (g_alarm_active && b) {
            wait_release(b);
            g_alarm_active      = 0;
            g_alarm_seconds_cnt = 0;
            buzzer_stop();
            b = 0; // evitar que el mismo botón se interprete en el modo activo
        }

        // btn[1] cicla entre modos (solo fuera de MODE_SET_ALARM)
        // Se detecta por flanco para evitar cambios múltiples en una pulsación
        if (g_mode != MODE_SET_ALARM) {
            int mode_btn_now = (b & 0x02) ? 1 : 0;
            if (mode_btn_now && !prev_mode_btn) {
                wait_release(0x02);

                // Secuencia de modos: Reloj > Cronómetro > Alarma > Reloj
                if (g_mode == MODE_CLOCK)
                    g_mode = MODE_STOPWATCH;
                else if (g_mode == MODE_STOPWATCH)
                    g_mode = MODE_ALARM;
                else
                    g_mode = MODE_CLOCK;

                // Flash de LEDs para indicar el cambio de modo
                *leds = 0xFFFF;
                delay_cycles(400000);
                *leds = 0x0000;

                // Actualizar display inmediatamente con el contenido del nuevo modo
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

        // Despachar al handler del modo activo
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