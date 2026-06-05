# Roadmap Actualizado — Proyecto 4: Reloj Digital MicroBlaze V
**EL3313 Taller de Diseño Digital | I Semestre 2026**

---

## Estado Actual

| Componente | Estado |
|---|---|
| MicroBlaze V + Hello World en hardware | ✅ Completo |
| RTC Controller (SV + testbench 9/9 PASS) | ✅ Listo para empaquetar |
| Display Controller (SV + testbench) | ✅ Listo para empaquetar |
| Block Design integrado | ⬜ Pendiente |
| Constraints (.xdc) | ⬜ Pendiente |
| Drivers C + aplicación principal | ⬜ Pendiente |

---

## Decisiones de Arquitectura (Revisadas)

### Periféricos custom (2 — cumple el mínimo obligatorio)
- **RTC Controller**: `rtc_controller_v1_0` — timekeeping HH:MM:SS, interfaz AXI4-Lite, salidas directas `rtc_hours`, `rtc_minutes`, `rtc_tick_1hz`
- **Display Controller**: `display_controller_v1_0` — multiplexación 4 dígitos, BCD→7seg, parpadeo, interfaz AXI4-Lite

### IPs de Vivado (sustituyen a los periféricos restantes)
| IP | Instancia | Función en el sistema |
|---|---|---|
| AXI Timer | `timer_0` | Timer 0: tick de 10ms para cronómetro (ISR). Timer 1: PWM para buzzer |
| AXI GPIO | `gpio_buttons` | 6 entradas de botones (MODE, SET, UP, DOWN, START/STOP, RESET) |
| AXI GPIO | `gpio_leds` | Salidas de LEDs (segundos, alarma activa, modo, cronómetro corriendo) |
| AXI Interrupt Controller | `intc_0` | Concentra interrupciones: timer, botones, RTC tick |

> La lógica de **alarma** y **cronómetro** (conteo, comparación, estados) se implementa en software C, no en hardware dedicado. El hardware solo provee el tick de referencia y las E/S físicas.

### Nota sobre el archivo de constraints
El archivo de constraints para proyectos en Vivado/Xilinx es de extensión **`.xdc`** (Xilinx Design Constraints), no `.cst`. El formato `.cst` corresponde al toolchain de Gowin FPGAs. En Vivado se agrega vía *Add Sources → Constraints → Create File*.

---

## Mapa de Memoria (Address Editor de Vivado)

| Dirección Base | IP / Periférico | Rango |
|---|---|---|
| `0x44A0_0000` | RTC Controller (custom) | 16 B (4 registros × 4 B) |
| `0x44A1_0000` | Display Controller (custom) | 16 B (mínimo, según diseño) |
| `0x44A2_0000` | AXI Timer (`timer_0`) | 64 B (espacio estándar del IP) |
| `0x44A3_0000` | AXI GPIO botones (`gpio_buttons`) | 64 B |
| `0x44A4_0000` | AXI GPIO LEDs (`gpio_leds`) | 64 B |
| `0x44A5_0000` | AXI Interrupt Controller (`intc_0`) | 64 B |

> Estas direcciones deben coincidir exactamente entre el Address Editor de Vivado y los `#define` de los drivers en C. Cualquier desajuste produce faults silenciosos muy difíciles de depurar.

---

## Plan de Trabajo Restante

El trabajo se organiza en **3 etapas secuenciales**: primero el hardware queda fijo (bitstream), luego los drivers, luego la aplicación. No mezclar etapas.

---

### Etapa 1 — Empaquetado e Integración Hardware

#### Paso 1: Empaquetar RTC Controller como IP

Antes de abrir Vivado:
```systemverilog
// En rtc_controller_v1_0_S_AXI.sv, restaurar:
localparam integer PRESCALER_MAX = 100_000_000 - 1;  // producción
// (el testbench usa SIM_PRESC = 99 — no tocarlo)
```

En Vivado: *Tools → Create and Package New IP → Package a specified directory*, apuntar a la carpeta con los dos `.sv`. Verificar en *Ports and Interfaces* que `s00_axi` tenga VLNV `xilinx.com:interface:aximm_rtl:1.0` y Mode = `slave`. Verificar en *Addressing and Memory* que el rango cubre 16 bytes mínimo. Hacer *Re-Package IP*.

#### Paso 2: Empaquetar Display Controller como IP

Mismo procedimiento que el RTC Controller. Verificar que las salidas de los segmentos (`seg_out[6:0]`) y las habilitaciones de dígito (`dig_en[3:0]`) estén declaradas como puertos normales (no como interfaz AXI) para que aparezcan como señales libres en el Block Design y puedan conectarse al archivo de constraints.

#### Paso 3: Completar el Block Design

Agregar al Block Design (en este orden para no perder conexiones):
1. RTC Controller (custom IP recién empaquetado)
2. Display Controller (custom IP recién empaquetado)
3. AXI Timer — configurar con dos contadores activos:
   - Timer 0: modo *Interval*, 10 ms → valor de carga = `1_000_000 - 1` a 100 MHz, con interrupción habilitada
   - Timer 1: modo *Generate* (PWM), período y ancho de pulso configurables por software → salida `pwm0` al buzzer
4. AXI GPIO (instancia `gpio_buttons`): 6 bits de entrada, interrupción habilitada en cambio de estado
5. AXI GPIO (instancia `gpio_leds`): bits de salida, sin interrupción
6. AXI Interrupt Controller: conectar salidas de interrupción del Timer, GPIO botones y RTC (si se requiere), al puerto `intr` del MicroBlaze V

Conexiones especiales fuera del AXI Interconnect:
- `rtc_hours[4:0]` → señal externa (no conectar a ningún otro IP de hardware; la lógica de alarma es software)
- `rtc_minutes[5:0]` → señal externa
- `rtc_tick_1hz` → puede conectarse como interrupción adicional al `intc_0` para despertar al procesador cada segundo si se desea

Ejecutar *Validate Design* y resolver todos los errores antes de continuar.

#### Paso 4: Crear el archivo de constraints (.xdc)

Crear `hw/constraints/top.xdc`. Mapear cada señal del Block Design a los pines físicos de la FPGA según el datasheet de la placa. Estructura mínima:

```xdc
# Clock principal
set_property PACKAGE_PIN <pin> [get_ports sys_clk]
set_property IOSTANDARD LVCMOS33 [get_ports sys_clk]
create_clock -period 10.000 -name sys_clk [get_ports sys_clk]

# Reset
set_property PACKAGE_PIN <pin> [get_ports sys_rst_n]
set_property IOSTANDARD LVCMOS33 [get_ports sys_rst_n]

# Botones (6)
set_property PACKAGE_PIN <pin> [get_ports {btn[0]}]  # MODE
set_property PACKAGE_PIN <pin> [get_ports {btn[1]}]  # SET
set_property PACKAGE_PIN <pin> [get_ports {btn[2]}]  # UP
set_property PACKAGE_PIN <pin> [get_ports {btn[3]}]  # DOWN
set_property PACKAGE_PIN <pin> [get_ports {btn[4]}]  # START/STOP
set_property PACKAGE_PIN <pin> [get_ports {btn[5]}]  # RESET
set_property IOSTANDARD LVCMOS33 [get_ports {btn[*]}]

# Display 7-segmentos — segmentos (7 bits)
set_property PACKAGE_PIN <pin> [get_ports {seg[0]}]  # segmento a
# ... (seg[1] a seg[6])
set_property IOSTANDARD LVCMOS33 [get_ports {seg[*]}]

# Display 7-segmentos — habilitación de dígitos (4 bits)
set_property PACKAGE_PIN <pin> [get_ports {dig_en[0]}]
# ... (dig_en[1] a dig_en[3])
set_property IOSTANDARD LVCMOS33 [get_ports {dig_en[*]}]

# LEDs
set_property PACKAGE_PIN <pin> [get_ports {led[0]}]  # segundos / parpadeo 1Hz
set_property PACKAGE_PIN <pin> [get_ports {led[1]}]  # alarma habilitada
set_property PACKAGE_PIN <pin> [get_ports {led[2]}]  # alarma activa
set_property PACKAGE_PIN <pin> [get_ports {led[3]}]  # cronómetro corriendo
set_property IOSTANDARD LVCMOS33 [get_ports {led[*]}]

# Buzzer (salida PWM del AXI Timer)
set_property PACKAGE_PIN <pin> [get_ports buzzer]
set_property IOSTANDARD LVCMOS33 [get_ports buzzer]

# UART (para debug desde Vitis)
set_property PACKAGE_PIN <pin> [get_ports uart_tx]
set_property PACKAGE_PIN <pin> [get_ports uart_rx]
set_property IOSTANDARD LVCMOS33 [get_ports uart_tx]
set_property IOSTANDARD LVCMOS33 [get_ports uart_rx]
```

> Reemplazar `<pin>` con los valores reales del pinout de la placa. Consultar el manual o el archivo `.xdc` de referencia que provee el fabricante de la placa.

#### Paso 5: Sintetizar, implementar, generar bitstream y exportar

```
1. Síntesis: Run Synthesis → resolver warnings críticos
2. Implementación: Run Implementation
3. Verificar Timing Report: ningún "VIOLATED" admisible en setup/hold
4. Generar Bitstream: Generate Bitstream
5. Exportar: File → Export → Export Hardware → incluir bitstream → genera .xsa
```

El `.xsa` es el archivo que importa Vitis. Cualquier cambio en el hardware (aunque sea un pin) requiere repetir este paso completo y actualizar la plataforma en Vitis.

---

### Etapa 2 — Drivers en C

Crear un archivo `.h` por periférico en `sw/drivers/`. Cada driver define las direcciones y funciones de acceso. El software de aplicación solo llama funciones del driver, nunca usa `Xil_In32`/`Xil_Out32` directamente en `main.c`.

#### `rtc_driver.h` (ya documentado, completar si falta)
Funciones mínimas: `rtc_get_hours()`, `rtc_get_minutes()`, `rtc_get_seconds()`, `rtc_set_time(hh, mm)`, `rtc_enable()`, `rtc_reset()`.

#### `display_driver.h`
```c
#define DISP_BASE         0x44A10000
#define DISP_DATA_REG    (DISP_BASE + 0x00)  // [15:12]=dig3 [11:8]=dig2 [7:4]=dig1 [3:0]=dig0
#define DISP_CTRL_REG    (DISP_BASE + 0x04)  // [0]=BLINK_EN, [3:1]=BLINK_MASK (qué dígitos parpadean)

void display_write(uint8_t d3, uint8_t d2, uint8_t d1, uint8_t d0);
void display_set_blink(uint8_t mask);   // mask: qué dígitos parpadean (bit por dígito)
void display_clear_blink(void);
```

#### `timer_driver.h` (para cronómetro — AXI Timer)
El AXI Timer IP de Xilinx tiene su propio driver BSP (`xtmrctr.h`) generado por Vitis. Se puede usar directamente:
```c
#include "xtmrctr.h"
// Timer 0: interval 10ms para ISR del cronómetro
// Timer 1: PWM para buzzer — XTmrCtr_SetOptions con XTC_PWM_ENABLE_OPTION
```

#### `gpio_driver.h` (para botones y LEDs — AXI GPIO)
El AXI GPIO IP tiene su driver BSP (`xgpio.h`). Usar las funciones de Xilinx directamente:
```c
#include "xgpio.h"
XGpio gpio_buttons, gpio_leds;

// En init:
XGpio_Initialize(&gpio_buttons, XPAR_GPIO_BUTTONS_DEVICE_ID);
XGpio_SetDataDirection(&gpio_buttons, 1, 0xFF); // canal 1 = entradas
XGpio_Initialize(&gpio_leds, XPAR_GPIO_LEDS_DEVICE_ID);
XGpio_SetDataDirection(&gpio_leds, 1, 0x00);    // canal 1 = salidas
```

#### `buzzer_driver.h`
```c
// Configura AXI Timer 1 en modo PWM con la frecuencia indicada (Hz)
void buzzer_start(uint32_t freq_hz);
void buzzer_stop(void);
void buzzer_set_pattern(uint8_t pattern); // PATTERN_CONTINUOUS, PATTERN_INTERMITTENT
```

---

### Etapa 3 — Aplicación Principal en C

#### Configuración de interrupciones

Fuentes de interrupción y sus ISRs:

| Fuente | ISR | Acción en la ISR |
|---|---|---|
| AXI Timer 0 (10ms) | `isr_timer_10ms` | Incrementar contadores del cronómetro; setear flag `tick_10ms` |
| AXI GPIO botones | `isr_buttons` | Leer estado de botones, detectar flanco, setear flag de evento |
| RTC tick_1hz (opcional) | `isr_rtc_tick` | Setear flag `tick_1hz` para actualización de display en modo reloj |

Regla: **las ISRs solo setean flags y leen registros**. Toda la lógica de estado y actualizaciones de display ocurre en el bucle principal (`main` loop) cuando procesa esos flags.

```c
// Estructura de flags compartidos ISR ↔ main
volatile uint8_t flag_tick_10ms  = 0;
volatile uint8_t flag_tick_1hz   = 0;
volatile uint8_t flag_btn_event  = 0;
volatile uint8_t last_btn_state  = 0;  // estado leído en la ISR
```

#### Máquina de estados principal

```
                       MODE
           ┌────────────────────────────┐
           ▼                            │
    ┌─────────────┐  MODE  ┌──────────────────┐  MODE  ┌─────────────────┐
    │ MODE_CLOCK  │───────►│  MODE_ALARM       │───────►│ MODE_STOPWATCH  │
    └──────┬──────┘        └────────┬─────────┘        └────────┬────────┘
           │ SET                    │ SET                        │ START/STOP
           ▼                        ▼                            ▼
    ┌─────────────┐        ┌──────────────────┐        ┌─────────────────┐
    │CONFIG_CLOCK │        │  CONFIG_ALARM     │        │  SW_RUNNING /   │
    │  HH → MM   │        │  HH → MM → EN/DIS │        │  SW_STOPPED     │
    └──────┬──────┘        └──────────────────┘        └─────────────────┘
           │ SET (confirmar) / RESET (cancelar)
           ▼
    Vuelve a MODE_CLOCK
```

#### Modo Reloj
- Display muestra HH:MM (usando dígitos del RTC)
- En `tick_1hz`: actualizar display, toggle LED de segundos
- Verificar si la alarma debe activarse: `if (alarm_enabled && rtc_hh == alarm_hh && rtc_mm == alarm_mm && rtc_ss == 0)`
- Sub-estado CONFIG_CLOCK: parpadear dígitos del campo activo, botones UP/DOWN modifican el valor temporal, SET confirma y llama a `rtc_set_time()`, RESET descarta

#### Modo Alarma
- Display muestra `A HH:MM` (dígito A se puede mapear como carácter especial en el Display Controller, o usar un LED dedicado como indicador)
- SET entra a CONFIG_ALARM: configurar `alarm_hh` y `alarm_mm` con UP/DOWN, habilitar/deshabilitar con otro ciclo de SET
- La activación ocurre en el handler de `tick_1hz`, no en una ISR dedicada:
  ```c
  if (flag_tick_1hz) {
      flag_tick_1hz = 0;
      if (alarm_enabled && !alarm_triggered) {
          uint8_t hh = rtc_get_hours();
          uint8_t mm = rtc_get_minutes();
          uint8_t ss = rtc_get_seconds();
          if (hh == alarm_hh && mm == alarm_mm && ss == 0) {
              alarm_triggered = 1;
              alarm_seconds_count = 0;
              buzzer_start(2000); // 2 kHz
          }
      }
      if (alarm_triggered) {
          alarm_seconds_count++;
          if (alarm_seconds_count >= 60) alarm_triggered = 0; // auto-apagar a los 60s
      }
  }
  ```
- Cualquier botón cancela la alarma activa

#### Modo Cronómetro
- Variables en software: `sw_seconds`, `sw_centis` (centésimas), `sw_running`
- ISR timer 10ms incrementa los contadores cuando `sw_running == 1`:
  ```c
  void isr_timer_10ms(void *data) {
      XTmrCtr_Reset(&timer, 0);
      flag_tick_10ms = 1;
      if (sw_running) {
          sw_centis++;
          if (sw_centis >= 100) { sw_centis = 0; sw_seconds++; }
          if (sw_seconds >= 100) { sw_seconds = 0; sw_centis = 0; } // overflow → 00.00
      }
  }
  ```
- Display muestra SS.CC usando el Display Controller
- START/STOP togglea `sw_running`; RESET pone ambos contadores a 0

---

## Issues de GitLab

Organizar en **4 milestones**. Crear las etiquetas: `hardware`, `software`, `docs`, `testing`.

---

### Milestone 1: Integración Hardware

---

**Issue #1 — Empaquetar RTC Controller como IP en Vivado**
`hardware` | Prioridad: Alta | Bloqueante para Issues #4 y #5

Descripción:
Restaurar `PRESCALER_MAX = 100_000_000 - 1` en `rtc_controller_v1_0_S_AXI.sv` (el testbench conserva `SIM_PRESC = 99`, no tocarlo). Empaquetar usando *Tools → Create and Package New IP*. Verificar interfaz AXI4-Lite slave y rango de 16 bytes en *Addressing and Memory*. Hacer *Re-Package IP*.

Criterio de cierre: el IP aparece en el catálogo del Block Design y puede instanciarse sin errores.

---

**Issue #2 — Empaquetar Display Controller como IP en Vivado**
`hardware` | Prioridad: Alta | Bloqueante para Issues #4 y #5

Descripción:
Mismo procedimiento que el Issue #1. Verificar que los puertos de salida física (`seg_out[6:0]`, `dig_en[3:0]`) estén expuestos como señales libres (no interfaces AXI) para que sean accesibles desde el wrapper top-level y mapeables en el `.xdc`.

Criterio de cierre: el IP aparece en el catálogo y los puertos físicos son visibles al instanciarlo en el Block Design.

---

**Issue #3 — Agregar y configurar IPs de Vivado al Block Design**
`hardware` | Prioridad: Alta | Depende de: #1, #2

IPs a agregar y configuración mínima:
- **AXI Timer**: habilitar los dos contadores. Timer 0: modo Interval. Timer 1: modo Generate (PWM). Habilitar interrupciones en Timer 0.
- **AXI GPIO** (instancia `gpio_buttons`): ancho 6 bits, dirección = entrada, habilitar interrupción por canal.
- **AXI GPIO** (instancia `gpio_leds`): ancho 4 bits, dirección = salida, sin interrupción.
- **AXI Interrupt Controller**: agregar y conectar las salidas de interrupción del AXI Timer y del AXI GPIO botones.

Criterio de cierre: todos los IPs instanciados y configurados, conexiones AXI Interconnect completadas.

---

**Issue #4 — Asignar mapa de memoria en el Address Editor**
`hardware` | Prioridad: Alta | Depende de: #3

Asignar exactamente las direcciones base definidas en el mapa de memoria de este documento. Verificar que no haya solapamiento de rangos. Exportar captura del Address Editor como evidencia en `docs/`.

Criterio de cierre: Address Editor sin conflictos; las direcciones coinciden con los `#define` de los drivers.

---

**Issue #5 — Crear archivo de constraints top.xdc**
`hardware` | Prioridad: Alta | Depende de: #3

Crear `hw/constraints/top.xdc` con el pinout completo de la placa: clock, reset, 6 botones, 7 segmentos (7 pines), habilitación de dígitos (4 pines), LEDs (4 pines), salida PWM del buzzer, UART TX/RX. Consultar el documento de referencia de la placa para los números de pin correctos.

Criterio de cierre: síntesis sin errores de puertos sin conectar (`UNCONNECTED` en señales de I/O).

---

**Issue #6 — Sintetizar, implementar y exportar hardware (.xsa)**
`hardware` | Prioridad: Alta | Depende de: #4, #5

Ejecutar síntesis completa → implementación → verificar Timing Report (sin violaciones setup/hold) → generar bitstream → exportar `.xsa` incluyendo el bitstream.

Guardar en `docs/` capturas del Timing Summary y Utilization Report.

Criterio de cierre: archivo `.xsa` generado, bitstream cargable en la FPGA, Timing Report sin paths violados.

---

### Milestone 2: Drivers en C

---

**Issue #7 — Driver del RTC Controller**
`software` | Depende de: #6

Completar/verificar `sw/drivers/rtc_driver.h` con las funciones definidas en `rtc_controller_doc.md`. Probar desde Vitis: configurar una hora, leer de vuelta por UART, confirmar que los valores coinciden. Confirmar que el RTC avanza en hardware.

---

**Issue #8 — Driver del Display Controller**
`software` | Depende de: #6

Crear `sw/drivers/display_driver.h`. Implementar `display_write(d3, d2, d1, d0)` y `display_set_blink(mask)`. Probar mostrando secuencias de dígitos en hardware y verificar parpadeo.

---

**Issue #9 — Configurar AXI Interrupt Controller e ISRs**
`software` | Depende de: #7, #8

Inicializar el `XIntc` en Vitis. Registrar ISRs para: Timer 0 (10ms), GPIO botones. Verificar por UART que cada interrupción dispara correctamente con un contador de interrupciones recibidas.

Este issue es bloqueante para toda la lógica de aplicación.

---

**Issue #10 — Driver AXI Timer (cronómetro) y buzzer PWM**
`software` | Depende de: #9

Usar el BSP `xtmrctr.h` para:
- Configurar Timer 0 en interval mode con carga `1_000_000 - 1` (10ms a 100MHz). Verificar que la ISR dispara cada 10ms contando por UART.
- Configurar Timer 1 en modo Generate/PWM con frecuencia parametrizable. Verificar la señal en el buzzer.

Crear `sw/drivers/buzzer_driver.h` con `buzzer_start(freq_hz)` y `buzzer_stop()`.

---

**Issue #11 — Driver AXI GPIO (botones y LEDs)**
`software` | Depende de: #9

Usar el BSP `xgpio.h`. Implementar detección de flanco en la ISR del GPIO (comparar estado anterior con estado actual para detectar press/release). Crear `sw/drivers/ui_driver.h` con `ui_get_event()` que retorna qué botón se presionó. Probar cada botón físicamente.

---

### Milestone 3: Lógica de Aplicación

---

**Issue #12 — FSM principal y estructura de estados**
`software` | Depende de: #9, #10, #11

Implementar el esqueleto de la máquina de estados en `sw/app/main.c` con los estados: `MODE_CLOCK`, `MODE_ALARM`, `MODE_STOPWATCH`, `CONFIG_CLOCK`, `CONFIG_ALARM`. La transición entre modos con el botón MODE debe funcionar correctamente. El display debe mostrar algo coherente en cada modo (aunque sea provisional). No implementar aún la lógica interna de cada modo.

---

**Issue #13 — Modo Reloj completo**
`software` | Depende de: #12

- Visualización HH:MM actualizada cada segundo en el display
- LED de segundos parpadeando a 1Hz
- LED de alarma habilitada activo cuando corresponde
- Sub-estados CONFIG_CLOCK funcionales: parpadeo del dígito activo, UP/DOWN ajustan el valor, SET confirma llamando a `rtc_set_time()`, RESET cancela sin guardar

---

**Issue #14 — Modo Alarma completo**
`software` | Depende de: #13

- Visualización del tiempo de alarma configurado en el display
- Configuración de `alarm_hh` y `alarm_mm` con UP/DOWN en sub-estado CONFIG_ALARM
- Habilitación/deshabilitación de la alarma
- Activación automática en el handler de `tick_1hz`: comparación con tiempo actual, activar buzzer + LED por 60s o hasta cancelación con cualquier botón

---

**Issue #15 — Modo Cronómetro completo**
`software` | Depende de: #13

- Variables `sw_seconds`, `sw_centis` incrementadas en la ISR del timer de 10ms
- Visualización SS.CC en el display
- START/STOP togglea el flag `sw_running`
- RESET limpia ambos contadores a 0
- LED indicando que el cronómetro está corriendo
- Verificar precisión: medir 10 segundos reales contra el cronómetro del sistema

---

### Milestone 4: Validación y Entregables

---

**Issue #16 — Testing exhaustivo en hardware**
`testing` | Depende de: #13, #14, #15

Verificar los siguientes casos:
- Operación simultánea: el reloj avanza mientras se usa el cronómetro y mientras la alarma está activa
- Wrap-around 23:59 → 00:00
- Wrap-around cronómetro en 99.99 → 00.00
- Activación de alarma a la hora exacta configurada
- Cancelación de alarma con cada botón
- Debounce: presionar botones rápidamente sin eventos duplicados
- Configurar una hora, reiniciar la placa, verificar que el RTC parte desde 00:00 (no hay persistencia — es el comportamiento esperado)

Documentar resultados en `docs/informe.md`.

---

**Issue #17 — Análisis de timing y recursos**
`testing` | Depende de: #6

Documentar en `docs/informe.md`:
- Tabla del Utilization Report: LUTs, FFs, BRAMs, DSPs (total y por módulo custom)
- Frecuencia máxima alcanzada (Timing Summary → WNS)
- Identificar la ruta crítica si el WNS es menor a 2ns

---

**Issue #18 — Completar documentación técnica**
`docs` | Depende de: #16, #17

Completar `docs/informe.md` con:
- Diagrama de estados de la FSM principal (puede ser ASCII o imagen)
- Tabla formal de registros AXI de RTC Controller y Display Controller
- Capturas de simulación del testbench con resultado GLOBAL PASS
- Tablas de utilización y análisis de timing
- Análisis crítico: qué funcionó, qué fue difícil, qué se mejoraría

Verificar que `docs/diseno.md` refleja la arquitectura final implementada (no la propuesta inicial).

---

## Secuencia de Dependencias

```
#1 Empaquetar RTC ──┐
                    ├──► #3 IPs Vivado ──► #4 Mapa memoria ──► #6 Bitstream + .xsa
#2 Empaquetar Disp ─┘                                 ▲
                                        #5 .xdc ──────┘
                                            
#6 .xsa ──► #7 Driver RTC ──────────────────────────────────────────────────────────┐
         ├─► #8 Driver Display ──────────────────────────────────────────────────── ├──► #12 FSM ──► #13 Reloj ──► #14 Alarma
         ├─► #9 Interrupciones ──► #10 Timer + Buzzer ──────────────────────────── ┘              └──────────────► #15 Cronómetro
                              └──► #11 GPIO botones + LEDs ──────────────────────────────────────────────────────┘
                                                                                      
#13 + #14 + #15 ──► #16 Testing ──► #17 Timing/Recursos ──► #18 Documentación
```

---

## Notas Finales

- Nunca modificar el `.xsa` manualmente. Si cambia cualquier cosa en el Block Design o las constraints, repetir desde síntesis completa.
- El AXI Timer BSP (`xtmrctr`) y el AXI GPIO BSP (`xgpio`) son generados automáticamente por Vitis al importar el `.xsa`. No hace falta escribir código de bajo nivel para esos periféricos.
- Las variables compartidas entre ISRs y el loop principal deben ser `volatile` para evitar que el compilador las optimice y elimine lecturas necesarias.
- Prioridad de trabajo: Issues #1 al #6 primero. No arrancar software hasta tener el bitstream cargando en la FPGA sin errores.
