# Documento de Diseño — Reloj Digital Embebido con MicroBlaze V
## Sistema de Alarma y Cronómetro

**Curso:** EL3313 Taller de Diseño Digital — I Semestre 2026  
**Plataforma:** Basys3 (FPGA Artix-7 `xc7a35tcpg236-1`)  
**Procesador:** MicroBlaze V (soft-core RISC-V de 32 bits)  
**Herramientas:** Vivado 2025.2 · Vitis 2025.2  
**Metodología:** Diseño modular — niveles 1 a 4

---

## 1. Diagrama de primer nivel

El sistema se concibe como un único bloque funcional que recibe señales del entorno físico y produce una respuesta al usuario, sin exponer ningún detalle interno.

**Objetivo.** Implementar un reloj digital embebido con tres modos de operación —reloj de tiempo real en formato HH:MM, alarma programable y cronómetro con resolución de centésimas de segundo— sobre una plataforma con procesador soft-core RISC-V y periféricos personalizados, operando sobre la tarjeta Basys3.

**Entradas.**

| Señal | Descripción |
|---|---|
| `sys_clock` | Reloj de 100 MHz del oscilador de la tarjeta (pin W5, single-ended) |
| `reset` | Reset general del sistema, activo alto |
| `push_buttons[3:0]` | Cuatro botones de usuario para navegación y control |
| `usb_uart_rxd` | Línea de recepción serie (depuración) |

**Salidas.**

| Señal | Descripción |
|---|---|
| `seg[6:0]` | Segmentos del display de siete segmentos (activo-bajo) |
| `dp` | Punto decimal del display (activo-bajo) |
| `an[3:0]` | Selección de ánodo del display multiplexado (activo-bajo) |
| `led[15:0]` | Banco de 16 LEDs para indicación de estado |
| `pwm0` | Señal PWM para control del buzzer |
| `usb_uart_txd` | Línea de transmisión serie (depuración) |

**Explicación general.** El bloque recibe un reloj estable y la interacción del usuario por botones, y a partir de ello mantiene el tiempo, gestiona la alarma y el cronómetro, y comunica el estado del sistema al usuario a través del display, los LEDs y el buzzer. Toda la funcionalidad queda encapsulada en este bloque único.

<!-- IMAGEN: Un solo bloque "Sistema de Reloj Digital Embebido" con las entradas a la izquierda y las salidas a la derecha -->

---

## 2. Diagrama de segundo nivel

El bloque único del primer nivel se subdivide en los subsistemas generales que lo componen, mostrando sus relaciones pero sin detallar bloques funcionales internos.

<!-- IMAGEN: Los subsistemas 2.1 a 2.8 como bloques con sus conexiones entre ellos -->

### 2.1 Subsistema de procesamiento y control

**Objetivo.** Ejecutar la lógica de control del sistema: máquina de estados de modos, gestión de la alarma, cronómetro y coordinación de todos los periféricos.  
**Entradas.** Reloj de sistema, reset, datos de los periféricos por el bus interno.  
**Salidas.** Comandos hacia los periféricos por el bus interno.  
**Explicación.** Es el núcleo del sistema. Contiene el procesador MicroBlaze V, su memoria de programa en Block RAM y la interconexión AXI que lo comunica con los periféricos.

### 2.2 Subsistema de reloj y reset

**Objetivo.** Acondicionar el reloj físico de 100 MHz y generar resets sincronizados y limpios para todo el sistema.  
**Entradas.** Reloj de 100 MHz de la tarjeta, reset externo.  
**Salidas.** Reloj de sistema distribuido, señal `locked`, resets sincronizados.  
**Explicación.** Garantiza que el resto de los subsistemas operen con un reloj estable y arranquen en orden correcto; el sistema solo sale de reset una vez que el reloj está garantizado.

### 2.3 Subsistema de temporización (RTC)

**Objetivo.** Mantener el tiempo actual en formato HH:MM:SS y generar una base de tiempo de 1 Hz precisa.  
**Entradas.** Reloj de sistema, comandos de configuración del procesador via AXI.  
**Salidas.** Registros de tiempo legibles via AXI, señales directas `rtc_hours`, `rtc_minutes`, `rtc_seconds`, `rtc_tick_1hz`.  
**Explicación.** Lleva la cuenta del tiempo de forma autónoma e independiente de la carga del procesador, garantizando precisión temporal.

### 2.4 Subsistema de visualización

**Objetivo.** Mostrar dígitos en el display multiplexado de siete segmentos y gestionar el parpadeo durante la configuración.  
**Entradas.** Dígitos BCD y opciones de control desde el procesador via AXI, reloj de sistema.  
**Salidas.** Señales `seg[6:0]`, `dp`, `an[3:0]` hacia el display físico.  
**Explicación.** Refresca los cuatro dígitos de forma continua y autónoma, liberando al procesador de mantener un lazo de temporización de refresco constante.

### 2.5 Subsistema de interfaz de usuario

**Objetivo.** Leer los botones de usuario y comandar el banco de LEDs de estado.  
**Entradas.** Botones físicos `push_buttons[3:0]`, comandos del procesador para los LEDs.  
**Salidas.** Estado de los botones hacia el procesador, encendido de `led[15:0]`.  
**Explicación.** Es el canal de entrada y de indicación visual entre el usuario y el sistema.

### 2.6 Subsistema de alerta audible

**Objetivo.** Generar el tono del buzzer durante la activación de la alarma.  
**Entradas.** Reloj de sistema, configuración de frecuencia desde el procesador via AXI.  
**Salidas.** Señal `pwm0` hacia el buzzer.  
**Explicación.** Produce una onda de frecuencia estable sin intervención continua del procesador una vez configurado.

### 2.7 Subsistema de comunicación serie

**Objetivo.** Proveer una consola de depuración por puerto serie USB.  
**Entradas.** `usb_uart_rxd`, datos del procesador.  
**Salidas.** `usb_uart_txd`.  
**Explicación.** Permite observar el comportamiento del sistema durante el desarrollo desde Vitis.

### 2.8 Subsistema de gestión de interrupciones

**Objetivo.** Concentrar las líneas de interrupción de los periféricos hacia el procesador.  
**Entradas.** Señales de interrupción del Timer y de la UART.  
**Salidas.** Línea de interrupción hacia el procesador.  
**Explicación.** Forma parte de la infraestructura base del procesador MicroBlaze V. En la versión implementada el firmware opera por sondeo (polling), por lo que este subsistema queda presente como infraestructura sin gobernar el flujo de control.

**Explicación del sistema completo.** El subsistema de reloj y reset alimenta a todos los demás. El de procesamiento coordina: lee el tiempo del RTC, escribe los dígitos en el subsistema de visualización, lee los botones y comanda los LEDs por el de interfaz de usuario, y configura el tono en el de alerta audible. El RTC y el display operan de forma autónoma sobre el reloj de sistema, descargando al procesador de las tareas de temporización continua.

---

## 3. Diagrama de tercer nivel

En este nivel se presenta el diagrama de bloques detallado del sistema con los bloques funcionales reales y sus interconexiones. Corresponde a la implementación en el IP Integrator de Vivado.

<img src="https://gitlab.com/grupo034420017/proyecto4/-/blob/master/doc/im%C3%A1genes/MicorblazeV.jpeg" width="700">

**Descripción de bloques funcionales.**

| Bloque | Función | Conexiones principales |
|---|---|---|
| `MicroBlaze V` | Procesador RISC-V de 32 bits; ejecuta el firmware | LMB instrucciones/datos, maestro AXI, MDM, interrupción |
| `Local Memory` | Programa y datos en Block RAM (32 KB) | Buses `ILMB` y `DLMB` |
| `Clocking Wizard` | Acondiciona el reloj de 100 MHz | Entrada `sys_clock` (W5), salida `clk_out1`, `locked` |
| `Processor System Reset` | Resets sincronizados | `locked` + `reset` → `mb_reset`, `peripheral_aresetn` |
| `AXI Interconnect` | Enruta maestro AXI hacia esclavos | Puerto maestro del procesador → todos los periféricos |
| `RTC Controller` (custom) | Mantiene HH:MM:SS, genera tick 1 Hz | AXI esclavo; salidas directas `rtc_hours/minutes/seconds/tick` |
| `Display Controller` (custom) | Multiplexa 4 dígitos, BCD→7seg, parpadeo | AXI esclavo; `seg[6:0]`, `dp`, `an[3:0]` a pines |
| `AXI GPIO` | Botones (canal 1, entrada) y LEDs (canal 2, salida) | AXI esclavo; `push_buttons_4bits`, `led_16bits` a pines |
| `AXI Timer` | Genera señal PWM del buzzer | AXI esclavo; `pwm0` a pin |
| `AXI UARTLite` | Consola serie de depuración | AXI esclavo; `rxd`/`txd` a pines |
| `AXI Interrupt Controller` | Concentra interrupciones hacia el procesador | AXI esclavo; `interrupt` al procesador |
| `Inline Concat` | Agrupa líneas de interrupción en un vector | Timer IRQ + UART IRQ → `dout[1:0]` al INTC |
| `MDM` | Depuración JTAG del procesador | `MBDEBUG_0` del procesador |

**Explicación del funcionamiento conjunto.** El `Clocking Wizard` y el `Processor System Reset` preparan reloj y reset. El `MicroBlaze V` carga el programa desde la `Local Memory` y, a través del `AXI Interconnect`, accede a todos los periféricos esclavo. El `RTC Controller` avanza el tiempo de forma autónoma y el procesador lo consulta periódicamente; el `Display Controller` refresca el display sin intervención del procesador una vez escritos los dígitos; el `AXI GPIO` media la lectura de botones y el encendido de LEDs; el `AXI Timer` mantiene la señal PWM del buzzer a la frecuencia configurada.

---

## 4. Diagrama de cuarto nivel

---

### 4.1 MicroBlaze V + Memoria local + MDM

<!-- IMAGEN: MicroBlaze V conectado a ILMB/DLMB hacia la Local Memory, puerto maestro AXI hacia el interconnect, MDM y línea de interrupción -->

**Nombre del módulo.** `microblaze_riscv_0` + `microblaze_riscv_0_local_memory` + `mdm_1`

**Objetivo.** Ejecutar el firmware de control del sistema y comunicarse con los periféricos via AXI4-Lite.

**Entradas.**

| Señal | Descripción |
|---|---|
| `Clk` | Reloj de sistema 100 MHz |
| `Reset` | Reset sincronizado del sistema |
| `INTERRUPT` | Línea del AXI Interrupt Controller |
| `ILMB` | Bus de instrucciones local |
| `DLMB` | Bus de datos local |
| `MBDEBUG_0` | Interfaz de depuración JTAG |

**Salidas.**

| Señal | Descripción |
|---|---|
| `M_AXI_DP` | Puerto maestro AXI hacia el interconnect de periféricos |
| `DEBUG` | Señales de depuración hacia el MDM |

**Relación con otros módulos.** El procesador es el maestro de todo el bus AXI; todos los periféricos son esclavos que responden a sus accesos. La memoria local provee instrucciones y datos con latencia fija.

**Funcionamiento.** El MicroBlaze V implementa el ISA RISC-V de 32 bits como soft-core sintetizado en la lógica del FPGA. Carga instrucciones y datos desde la BRAM local via los buses LMB. Para comunicarse con los periféricos emite transacciones AXI4-Lite a través de `M_AXI_DP`. El MDM permite cargar el ejecutable y depurar desde Vitis sin hardware adicional.

**Diseño y justificación.**

Se elige **MicroBlaze V** (variante RISC-V) sobre el MicroBlaze clásico por apoyarse en un ISA abierto y estándar, sin dependencia de un conjunto de instrucciones propietario.

Se usa **memoria local en Block RAM** en lugar de DDR externa porque el firmware completo ocupa menos de 32 KB; esto elimina el Memory Interface Generator (MIG), reduce la complejidad del diseño y garantiza latencia fija:

```
Latencia BRAM local = 1 ciclo (determinista)
Latencia DDR3      = variable (controlador, calibración, arbitración)
```

El modo **microcontrolador** del procesador (sin caché) es correcto porque la memoria local ya tiene latencia de un ciclo; la caché no aportaría beneficio y solo consumiría recursos adicionales.

---

### 4.2 Clocking Wizard + Processor System Reset

<!-- IMAGEN: Clocking Wizard recibe sys_clock (W5), entrega clk_out1 y locked; PSR recibe locked y reset externo, entrega mb_reset y peripheral_aresetn -->

**Nombre del módulo.** `clk_wiz_1` + `rst_clk_wiz_1_100M`

**Objetivo.** Acondicionar el reloj físico de la tarjeta y generar resets sincronizados para todos los bloques del sistema.

**Entradas.**

| Señal | Descripción |
|---|---|
| `clk_in1` | Reloj de 100 MHz del oscilador (pin W5, single-ended) |
| `reset` | Reset externo (botón de la tarjeta) |
| `dcm_locked` | Indica que el reloj sintetizado es estable |

**Salidas.**

| Señal | Descripción |
|---|---|
| `clk_out1` | Reloj de sistema de 100 MHz distribuido |
| `locked` | Reloj estable (1 = válido) |
| `mb_reset` | Reset del procesador |
| `peripheral_aresetn` | Reset activo-bajo para periféricos AXI |
| `interconnect_aresetn` | Reset activo-bajo para el interconnect AXI |

**Relación con otros módulos.** `clk_out1` alimenta a todos los bloques. Los resets sincronizados aseguran que ningún módulo arranque con un reloj inestable.

**Funcionamiento.** El Clocking Wizard recibe el reloj `single-ended` de 100 MHz del oscilador de la Basys3. La configuración como `single-ended` es obligatoria para esta placa; la opción diferencial causaría errores de síntesis. La señal `locked` se activa cuando la salida es estable. El Processor System Reset espera esa señal antes de liberar los resets.

**Diseño y justificación.**

Todo el sistema opera en un **único dominio de reloj de 100 MHz**, eliminando por completo los cruces de dominio de reloj (CDC) y el riesgo de metaestabilidad:

```
Dominios de reloj = 1  →  sincronizadores CDC = 0
Período           = 1 / 100 MHz = 10 ns
```

La señal `locked` garantiza la secuencia de arranque:

```
locked = 0  →  reset activo   →  ningún bloque opera
locked = 1  →  reset liberado →  sistema arranca ordenadamente
```

---

### 4.3 AXI Interconnect

<!-- IMAGEN: Un maestro (MicroBlaze) conectado al bloque de interconnect, y múltiples esclavos saliendo de él con sus rangos de dirección -->

**Nombre del módulo.** `microblaze_riscv_0_axi_periph`

**Objetivo.** Enrutar las transacciones AXI4-Lite del maestro hacia el esclavo correcto según la dirección y regresar la respuesta al maestro.

**Entradas/Salidas.** Puerto maestro AXI desde el procesador; puertos esclavos AXI hacia cada periférico; reloj y reset.

**Relación con otros módulos.** Sin él, todos los periféricos escucharían todas las transacciones simultáneamente y habría contención en el bus de retorno.

**Funcionamiento y diseño.** Decodifica la dirección de cada transacción y la rutea al esclavo cuyo rango de direcciones la cubre. IP estándar de Xilinx configurado automáticamente por el IP Integrator.

**Justificación de AXI4-Lite sobre AXI4 completo.** Los periféricos solo requieren accesos de registro simples sin ráfagas:

```
AXI4 completo: soporte de ráfagas hasta 256 beats → mayor área de lógica
AXI4-Lite:     transacciones de una sola palabra   → menor área, suficiente para registros
```

---

### 4.4 RTC Controller (módulo personalizado)

<!-- IMAGEN: Bloque con interfaz AXI4-Lite a la izquierda, prescaler de 27 bits y cadena de contadores HH:MM:SS adentro, salidas rtc_hours/minutes/seconds/tick_1hz a la derecha -->

**Nombre del módulo.** `rtc_controller_v1_0`  
**Archivos fuente.** `rtc_controller_v1_0.sv` (wrapper), `rtc_controller_v1_0_S_AXI.sv` (lógica)

**Objetivo.** Mantener el tiempo actual del sistema en formato HH:MM:SS y generar un pulso preciso de 1 Hz a partir del reloj de 100 MHz, configurable y legible por el procesador a través de la interfaz AXI4-Lite.

**Entradas.**

| Señal | Ancho | Descripción |
|---|---|---|
| `S_AXI_ACLK` | 1 | Reloj de sistema (100 MHz) |
| `S_AXI_ARESETN` | 1 | Reset síncrono activo-bajo |
| `S_AXI_AWADDR` | 4 | Dirección de escritura AXI |
| `S_AXI_AWVALID` | 1 | Handshake: dirección de escritura válida |
| `S_AXI_WDATA` | 32 | Dato de escritura |
| `S_AXI_WSTRB` | 4 | Strobes de byte |
| `S_AXI_WVALID` | 1 | Dato de escritura válido |
| `S_AXI_BREADY` | 1 | Master listo para recibir respuesta |
| `S_AXI_ARADDR` | 4 | Dirección de lectura AXI |
| `S_AXI_ARVALID` | 1 | Dirección de lectura válida |
| `S_AXI_RREADY` | 1 | Master listo para recibir dato |

**Salidas.**

| Señal | Ancho | Descripción |
|---|---|---|
| `S_AXI_AWREADY` | 1 | Esclavo listo para dirección de escritura |
| `S_AXI_WREADY` | 1 | Esclavo listo para dato |
| `S_AXI_BRESP` | 2 | Respuesta de escritura (OKAY = `2'b00`) |
| `S_AXI_BVALID` | 1 | Respuesta válida |
| `S_AXI_ARREADY` | 1 | Esclavo listo para dirección de lectura |
| `S_AXI_RDATA` | 32 | Dato de lectura |
| `S_AXI_RRESP` | 2 | Respuesta de lectura (OKAY = `2'b00`) |
| `S_AXI_RVALID` | 1 | Dato de lectura válido |
| `rtc_hours` | 5 | Hora actual (0–23), binario natural |
| `rtc_minutes` | 6 | Minuto actual (0–59), binario natural |
| `rtc_seconds` | 6 | Segundo actual (0–59), binario natural |
| `rtc_tick_1hz` | 1 | Pulso de 1 ciclo de reloj por segundo |

**Relación con otros módulos.** Recibe comandos de configuración del procesador por AXI. Las salidas directas de tiempo están disponibles como señales de hardware para interconexión sin pasar por el bus, eliminando la latencia de bus en cualquier comparación realizada en hardware.

**Funcionamiento.** Un prescaler divide el reloj de 100 MHz hasta producir un tick exacto de 1 Hz. Cada tick incrementa una cadena de contadores con desbordamiento que envuelve correctamente segundos, minutos y horas.

**Diseño.**

*Prescaler:*

```
PRESCALER_MAX = 100_000_000 − 1 = 99_999_999

Bits necesarios = ceil(log₂(100_000_000)) = ceil(26.575) = 27 bits
Rango contador 27 bits = 0 a 134_217_727 > 99_999_999  ✓

Período del tick = 100_000_000 ciclos × (1 / 100_000_000 Hz) = 1 s exacto
```

*Cadena de contadores:*

```
tick_1hz → SS: 0 → 59 → 0  (al llegar a 59 incrementa MM)
           MM: 0 → 59 → 0  (al llegar a 59 incrementa HH)
           HH: 0 → 23 → 0
```

*Política de saneo en carga manual:* `HH > 23 → HH = 0`, `MM > 59 → MM = 0`, `SS` siempre se reinicia a 0. Protege la integridad del tiempo sin requerir validación en software.

*Auto-clear del bit LOAD:* `CTRL_REG[2]` se limpia automáticamente al ciclo siguiente, evitando recargas repetidas si el software no lo limpia de forma explícita.

*Mapa de registros:*

| Offset | Registro | Tipo | Campos | Semántica |
|---|---|---|---|---|
| `0x00` | `TIME_REG` | R | `[28:24]`=HH, `[21:16]`=MM, `[13:8]`=SS | Lectura del tiempo actual |
| `0x04` | `SET_REG` | W/R-echo | `[28:24]`=HH, `[21:16]`=MM | Valor a cargar |
| `0x08` | `CTRL_REG` | W/R-echo | `[2]`=LOAD, `[1]`=EN, `[0]`=RST | Control |
| `0x0C` | `STATUS_REG` | R | `[0]`=TICK_1HZ | Pulso de 1 Hz |

*Secuencia de configuración de hora:*

```
1. Escribir CTRL_REG con EN=0            → detener conteo
2. Escribir SET_REG con HH y MM deseados
3. Escribir CTRL_REG con LOAD=1, EN=1    → cargar y reanudar
   (LOAD se auto-limpia al ciclo siguiente)
```

*Diagrama de estados del prescaler:*

```
      ARESETN=0 / RST=1
            │
            ▼
      ┌──────────┐
      │  RESET   │◄──────────────────────────────┐
      │  cnt = 0 │                                │ ARESETN=0 / RST=1
      └────┬─────┘                                │
           │ EN=1                                 │
           ▼                                      │
      ┌────────────────────────────────────────── ┤
      │  COUNTING: cnt < PRESCALER_MAX → cnt++    │
      └─────────────────┬─────────────────────────┘
                        │ cnt == PRESCALER_MAX
                        ▼
                  ┌──────────┐
                  │   TICK   │  tick_1hz = 1 (exactamente 1 ciclo)
                  │  cnt = 0 │
                  └──────────┘ → vuelve a COUNTING
```

<!-- IMAGEN: Diagrama de estados del prescaler y cadena de contadores HH:MM:SS del RTC -->

---

### 4.5 Display Controller (módulo personalizado)

<!-- IMAGEN: Flujo de datos — registros AXI → contador de refresco → mux BCD → decodificador 7seg + generador de ánodos + lógica de visibilidad → pines seg/an -->

**Nombre del módulo.** `display_controller_slave_lite_v1_0`  
**Archivos fuente.** `display_controller_slave_lite_v1_0.v` (wrapper), `display_controller_slave_lite_v1_0_S00_AXI.v` (lógica)

**Objetivo.** Controlar los cuatro dígitos del display de siete segmentos multiplexado de la Basys3, decodificando BCD a segmentos y gestionando un efecto de parpadeo para indicar el campo activo durante la configuración.

**Entradas.**

| Señal | Ancho | Descripción |
|---|---|---|
| `S_AXI_ACLK` | 1 | Reloj de sistema (100 MHz) |
| `S_AXI_ARESETN` | 1 | Reset síncrono activo-bajo |
| Bus AXI4-Lite | — | Canales de escritura (AW/W/B) y lectura (AR/R) completos |

**Salidas.**

| Señal | Ancho | Descripción |
|---|---|---|
| `seg[6:0]` | 7 | Segmentos del dígito activo (activo-bajo, orden `gfedcba`) |
| `dp` | 1 | Punto decimal (fijo apagado, `1'b1`) |
| `an[3:0]` | 4 | Selección de ánodo (activo-bajo, uno activo a la vez) |
| Bus AXI4-Lite | — | Señales de handshake y dato de lectura |

**Relación con otros módulos.** Recibe del procesador los cuatro dígitos en BCD y una palabra de control via AXI. Convierte esos datos en las señales eléctricas que encienden físicamente el display de forma completamente autónoma.

**Funcionamiento.** Dos contadores operan en paralelo. El contador de refresco avanza cíclicamente por los cuatro dígitos a alta velocidad; gracias a la persistencia visual, el usuario percibe los cuatro encendidos simultáneamente. El contador de parpadeo genera un estado que alterna a baja frecuencia; los dígitos marcados en la máscara se apagan durante la mitad del ciclo.

**Diseño.**

*Frecuencia de refresco:*

```
REFRESH_COUNT = 25_000 ciclos

f_total    = 100_000_000 Hz / 25_000 = 4_000 Hz = 4 kHz
f_dígito   = 4_000 Hz / 4 = 1_000 Hz = 1 kHz

Umbral de fusión visual del ojo humano ≈ 50 Hz por dígito
1 kHz >> 50 Hz  →  sin parpadeo perceptible  ✓

Bits del contador = ceil(log₂(25_000)) = ceil(14.61) = 15 bits  ✓
```

*Frecuencia de parpadeo:*

```
BLINK_MAX = 49_999_999 ciclos

f_parpadeo = 100_000_000 Hz / 49_999_999 ≈ 2 Hz
Ciclo: 0.5 s encendido / 0.5 s apagado  →  claramente perceptible  ✓

Bits del contador = ceil(log₂(50_000_000)) = ceil(25.57) = 26 bits  ✓
```

*Lógica de visibilidad:*

```
digit_visible = display_enable AND NOT(blink_mask[digit_select] AND NOT blink_state)

Si digit_visible = 0:  seg = 7'b1111_111  (todos apagados)
                       an  = 4'b1111      (todos ánodos apagados)
```

*Generador de ánodos* (activo-bajo, exactamente un cero a la vez):

```
digit_select = 2'b00  →  an = 4'b1110  (dígito 0, derecha)
digit_select = 2'b01  →  an = 4'b1101  (dígito 1)
digit_select = 2'b10  →  an = 4'b1011  (dígito 2)
digit_select = 2'b11  →  an = 4'b0111  (dígito 3, izquierda)
digit_visible = 0     →  an = 4'b1111  (apagado)
```

*Tabla de decodificación BCD→7 segmentos* (orden `gfedcba`, activo-bajo):

| BCD | `seg[6:0]` | Dígito | BCD | `seg[6:0]` | Dígito |
|---|---|---|---|---|---|
| 0 | `1000000` | 0 | 8 | `0000000` | 8 |
| 1 | `1111001` | 1 | 9 | `0010000` | 9 |
| 2 | `0100100` | 2 | A | `0001000` | A |
| 3 | `0110000` | 3 | B | `0000011` | b |
| 4 | `0011001` | 4 | C | `1000110` | C |
| 5 | `0010010` | 5 | D | `0100001` | d |
| 6 | `0000010` | 6 | E | `0000110` | E |
| 7 | `1111000` | 7 | F | `0001110` | F |

*Mapa de registros:*

| Offset | Registro | Campos | Semántica |
|---|---|---|---|
| `0x00` | `DIGITS` | `[3:0]`=D0, `[7:4]`=D1, `[11:8]`=D2, `[15:12]`=D3 | Cuatro nibbles BCD (D0 = dígito derecho) |
| `0x04` | `CTRL` | `[0]`=enable, `[7:4]`=blink_mask | Habilitación global y máscara de parpadeo |

---

### 4.6 AXI GPIO

<!-- IMAGEN: Bloque con canal 1 (botones, entrada, TRI=0xF) y canal 2 (LEDs, salida, TRI=0x0000), con la dirección base y los offsets de sus registros -->

**Nombre del módulo.** `axi_gpio_0`

**Objetivo.** Leer los cuatro botones de usuario y comandar el banco de 16 LEDs.

**Entradas/Salidas.**

| Señal | Dir. | Ancho | Descripción |
|---|---|---|---|
| `push_buttons_4bits_tri_i` | in | 4 | Botones físicos de la Basys3 |
| `led_16bits_tri_o` | out | 16 | LEDs de la Basys3 |
| Bus AXI4-Lite | in/out | — | Interfaz con el procesador |

**Relación con otros módulos.** El procesador lee el estado de los botones y escribe el patrón de LEDs a través del bus AXI.

**Funcionamiento y diseño.** Se configura como un bloque de doble canal: canal 1 como entrada (botones, TRI = `0xF`) y canal 2 como salida (LEDs, TRI = `0x0000`). Un único bloque cubre ambas funciones porque los dos canales conviven en el mismo espacio de registros con offsets de 0x00 a 0x0C:

```
Offset 0x00  →  GPIO  (canal 1: lectura de botones)
Offset 0x04  →  TRI   (canal 1: dirección, escribe 0xF = todo entrada)
Offset 0x08  →  GPIO2 (canal 2: escritura de LEDs)
Offset 0x0C  →  TRI2  (canal 2: dirección, escribe 0x0000 = todo salida)
```

---

### 4.7 AXI Timer

<!-- IMAGEN: Dos contadores internos (Timer 0 = período, Timer 1 = tiempo en alto), salida PWM = GenerateOut0 XOR GenerateOut1, con el bit GENT ruteando la señal al pin -->

**Nombre del módulo.** `axi_timer_0`

**Objetivo.** Generar la señal PWM del buzzer con frecuencia y ciclo de trabajo configurables por software.

**Entradas/Salidas.**

| Señal | Dir. | Descripción |
|---|---|---|
| `pwm0` | out | Señal PWM hacia el buzzer |
| Bus AXI4-Lite | in/out | Interfaz con el procesador |

**Relación con otros módulos.** El procesador configura frecuencia y ciclo de trabajo escribiendo los registros; el timer genera la onda de forma autónoma.

**Funcionamiento y diseño.** Modo PWM de dos contadores: Timer 0 define el período total; Timer 1 define el tiempo en alto. La salida es `GenerateOut0 XOR GenerateOut1`. El bit **GENT** (bit 2 de TCSR) es indispensable para enrutar la señal al pin; sin él el contador opera internamente sin producir salida externa.

*Cálculo de parámetros para una frecuencia dada:*

```
period = TIMER_CLK / freq_hz     (ciclos por período completo)
high   = period / 2              (ciclos en alto, duty = 50%)
TLR0   = period − 2
TLR1   = high − 2

Ejemplo para 5 kHz con TIMER_CLK = 100_000_000 Hz:
  period = 100_000_000 / 5_000 = 20_000 ciclos
  high   = 10_000 ciclos
  TLR0   = 19_998
  TLR1   = 9_998
```

*Secuencia de configuración:*

```
1. Escribir TLR0 y TLR1 con los valores calculados
2. TCSR0 = 0x00000236  →  fase LOAD Timer 0  (LOAD=1, ARHT=1, GENT=1)
3. TCSR1 = 0x00000036  →  fase LOAD Timer 1  (LOAD=1, ARHT=1, GENT=1)
4. TCSR1 = 0x00000096  →  Timer 1 corriendo  (ENT=1, ARHT=1, GENT=1, PWMA=1)
5. TCSR0 = 0x00000296  →  Timer 0 corriendo  (ENT=1, ARHT=1, GENT=1, PWMA=1)
```

---

### 4.8 AXI UARTLite

**Nombre del módulo.** `axi_uartlite_0`

**Objetivo.** Proveer una consola serie de depuración sobre el puente USB-UART integrado en la Basys3.

**Entradas/Salidas.** `usb_uart_rxd` (entrada), `usb_uart_txd` (salida), bus AXI4-Lite.

**Relación con otros módulos.** El procesador transmite y recibe caracteres ASCII para depuración durante el desarrollo. No interviene en la operación normal del reloj.

**Diseño.** IP estándar de Xilinx configurado a la tasa de baudios estándar para comunicación con la PC host via Vitis.

---

### 4.9 AXI Interrupt Controller + Inline Concat

<!-- IMAGEN: Inline Concat con In0 (Timer IRQ) e In1 (UART IRQ) → dout[1:0] → AXI INTC → interrupt al procesador -->

**Nombre del módulo.** `microblaze_riscv_0_axi_intc` + `microblaze_riscv_0_xlconcat`

**Objetivo.** Concentrar las líneas de interrupción de los periféricos en la única entrada de interrupción del procesador.

**Entradas del Inline Concat.**

| Señal | Descripción |
|---|---|
| `In0[0]` | Interrupción del AXI Timer |
| `In1[0]` | Interrupción del AXI UARTLite |

**Salidas.** `dout[1:0]` al AXI Interrupt Controller; `interrupt` al procesador.

**Relación con otros módulos.** El bloque Inline Concat es necesario porque el procesador tiene una sola línea de interrupción; el concat agrupa las fuentes individuales en un vector que el INTC decodifica.

**Diseño y justificación.** En la versión implementada el firmware opera por sondeo; el AXI Interrupt Controller queda instanciado como infraestructura del procesador MicroBlaze V. Se eligió el enfoque de sondeo por simplicidad de implementación y depuración: el flujo de ejecución es completamente lineal y predecible. La latencia de respuesta es suficiente dado que la interacción ocurre a escala humana y el bucle completa cada iteración en microsegundos.

---

## 5. Decisiones de diseño transversales

**Único dominio de reloj a 100 MHz.** Elimina los cruces de dominio de reloj (CDC), sus sincronizadores de dos flip-flops y el riesgo de metaestabilidad. Con 100 MHz y la carga lógica del sistema, el cierre de timing es holgado sobre el Artix-7 de la Basys3.

**RTC y Display en hardware.** El conteo de tiempo y el refresco del display son tareas de temporización continua. Resolverlas en hardware garantiza precisión (el reloj no se ve afectado por la carga del procesador) y ausencia de parpadeo visible (el display refresca de forma ininterrumpida).

**Alarma y cronómetro en software.** La comparación de la alarma y el conteo del cronómetro se resuelven en el bucle de software. Ambas funciones operan a escala de segundos y centésimas; la precisión del lazo de software es suficiente para la aplicación y simplifica el diseño hardware al no requerir periféricos adicionales.

**Cuatro botones con funciones multiplexadas.** La Basys3 tiene cinco botones físicos; se usan cuatro con significado distinto según el modo activo, cubriendo todas las funciones de navegación y configuración.

**Memoria local en BRAM.** El firmware ocupa menos de 32 KB. Usar BRAM local elimina el controlador de memoria externa, simplifica el diseño y aporta latencia fija y determinista.