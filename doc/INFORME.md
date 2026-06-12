# Informe Técnico — Reloj Digital Embebido con MicroBlaze V
## Sistema de Alarma y Cronómetro

**Curso:** EL3313 Taller de Diseño Digital — I Semestre 2026
**Plataforma:** Basys3 (FPGA Artix-7 `xc7a35tcpg236-1`)
**Procesador:** MicroBlaze V (soft-core RISC-V de 32 bits)
**Herramientas:** Vivado 2025.2 · Vitis 2025.2

---

## 1. Investigación previa

### 1.1 Procesador MicroBlaze V y arquitectura RISC-V

El procesador MicroBlaze V es la versión más reciente del soft-core de AMD/Xilinx para FPGAs de la familia Artix-7 y superiores. A diferencia del MicroBlaze clásico, que implementa un ISA propietario de AMD, el MicroBlaze V adopta el conjunto de instrucciones abierto **RISC-V** en su variante de 32 bits (RV32I), lo que elimina la dependencia de una arquitectura cerrada y alinea el diseño con un estándar abierto respaldado por la comunidad internacional y múltiples herramientas de compilación.

RISC-V es una arquitectura de conjunto de instrucciones reducido (RISC) de carga/almacenamiento: todas las operaciones aritméticas y lógicas se ejecutan entre registros, y el acceso a memoria se realiza exclusivamente mediante instrucciones `LOAD` y `STORE`. Cuenta con 32 registros de propósito general de 32 bits (x0–x31), donde x0 está cableado permanentemente a cero. El modelo de programación es predecible y ortogonal, lo que simplifica tanto la generación de código por parte del compilador como el análisis de rendimiento.

Como soft-core, el MicroBlaze V no es un circuito integrado físico independiente sino una descripción RTL que se sintetiza dentro de la lógica configurable del FPGA. Esto permite personalizar la configuración del procesador según los requerimientos de la aplicación: habilitar o deshabilitar caché, ajustar el tamaño de la memoria local, incluir o excluir el módulo de depuración y configurar las interfaces de bus, todo sin cambiar el silicio subyacente.

### 1.2 Protocolo AXI4-Lite

AXI4-Lite es un subconjunto del protocolo AMBA AXI4 definido por ARM, adoptado por Xilinx como el mecanismo estándar de comunicación entre el procesador y los periféricos en sus sistemas embebidos sobre FPGA. El protocolo organiza la comunicación en **cinco canales independientes**: canal de dirección de escritura (AW), canal de datos de escritura (W), canal de respuesta de escritura (B), canal de dirección de lectura (AR) y canal de datos de lectura (R).

Cada canal opera con un mecanismo de **handshake de dos señales**: `VALID` (el emisor indica que el dato o la dirección es válido) y `READY` (el receptor indica que está listo para aceptarlo). La transferencia ocurre únicamente cuando ambas señales están activas simultáneamente en el flanco de reloj. Este mecanismo desacopla al emisor del receptor: ninguno necesita conocer la latencia del otro, y la velocidad de la transacción se adapta automáticamente al módulo más lento.

AXI4-Lite simplifica AXI4 completo eliminando el soporte de transferencias en ráfaga y reduciendo el ancho de las señales de control. Esta simplificación lo hace ideal para periféricos basados en registros de control y estado, donde cada transacción accede a una única palabra de 32 bits. El costo de área es significativamente menor que AXI4 completo, y la lógica de control en el esclavo se reduce a dos máquinas de estado: una para escritura (estados Idle → Waddr → Wdata) y una para lectura (estados Idle → Raddr → Rdata).

### 1.3 Sistemas embebidos bare-metal

Un sistema bare-metal es aquel en el que el firmware del procesador se ejecuta directamente sobre el hardware sin ninguna capa de sistema operativo intermedia. No existe un planificador de tareas, ni gestión de memoria virtual, ni drivers del sistema operativo: el programa tiene acceso directo y completo a todos los recursos del procesador y los periféricos a través de sus direcciones físicas.

En un sistema bare-metal, la comunicación con los periféricos se realiza mediante **acceso a registros mapeados en memoria**: el compilador genera instrucciones `LOAD`/`STORE` hacia las direcciones físicas de los registros de cada periférico. Para garantizar que el compilador no optimice ni reordene esos accesos (lo cual podría producir comportamientos incorrectos al comunicarse con hardware), los punteros a registros de periféricos se declaran con el calificador `volatile`, que le indica al compilador que el valor en esa dirección puede cambiar en cualquier momento por causas externas al flujo del programa.

### 1.4 Displays de siete segmentos multiplexados

Un display de siete segmentos consiste en siete LEDs individuales (denominados a–g) dispuestos en forma de dígito, más un LED adicional para el punto decimal. En la Basys3, los cuatro dígitos del display comparten los siete pines de segmento pero tienen pines de ánodo independientes (`an[3:0]`). Dado que todos los segmentos están cableados en paralelo, solo puede mostrarse un dígito a la vez de forma física.

La técnica de **multiplexación temporal** resuelve este problema enciclando rápidamente entre los cuatro dígitos: en cada turno se activa el ánodo del dígito correspondiente y se presentan los segmentos de ese dígito. Si la frecuencia de ciclo es suficientemente alta (por encima de aproximadamente 50 Hz por dígito), la persistencia de la visión humana funde las imágenes individuales en una imagen estática percibida como cuatro dígitos encendidos simultáneamente.

La decodificación de BCD (Binary Coded Decimal) a segmentos consiste en una tabla combinacional que mapea cada valor de 4 bits (0–F) al patrón de 7 bits que enciende los segmentos correctos. En la Basys3, los segmentos son activo-bajo: un `0` en el pin enciende el segmento y un `1` lo apaga.

### 1.5 Generación de señales PWM

La modulación por ancho de pulso (PWM, Pulse Width Modulation) es una técnica para controlar la potencia entregada a una carga o para sintetizar señales analógicas a partir de una salida digital. Una señal PWM es una onda cuadrada de frecuencia fija cuyo ciclo de trabajo (duty cycle) —la fracción del período que la señal permanece en alto— es variable.

Para generar un tono audible con un buzzer piezoeléctrico se utiliza una señal PWM cuya frecuencia corresponde a la frecuencia del tono deseado. Un buzzer piezoeléctrico convierte las variaciones de tensión en vibraciones mecánicas; si la frecuencia de la señal está en el rango audible (aproximadamente 20 Hz a 20 kHz), produce un sonido perceptible. A 100 MHz de reloj de sistema, el período de la señal PWM en ciclos de reloj es `100_000_000 / f_hz`. Con un ciclo de trabajo del 50%, la señal permanece en alto durante la mitad de ese período.

### 1.6 Metodología de verificación con testbenches de autochequeo

Un testbench de autochequeo es un banco de pruebas que, además de estimular el dispositivo bajo prueba (DUT), evalúa automáticamente sus respuestas comparándolas con valores esperados preestablecidos. Cada comparación genera un resultado `[PASS]` o `[FAIL]` y actualiza contadores globales, permitiendo determinar el resultado de la verificación sin inspección manual de las formas de onda.

Esta metodología contrasta con los testbenches de inspección visual, donde el verificador debe examinar las señales en el simulador para determinar si el comportamiento es correcto. Los testbenches de autochequeo son reproducibles, escalables y adecuados para integración continua: un cambio en el diseño que rompa alguna funcionalidad se detecta automáticamente al ejecutar el testbench, sin necesidad de re-examinar manualmente todas las señales.

Para módulos con interfaces AXI4-Lite, el testbench implementa tareas reutilizables `axi_write` y `axi_read` que sintetizan el comportamiento del maestro: presentan `AWADDR`/`WDATA` con `VALID` activo, esperan `READY` del esclavo y verifican la respuesta. Esto permite que los casos de prueba operen a nivel de transacción lógica, sin necesidad de controlar manualmente cada señal del protocolo.

---

## 2. Enfoque de la solución y decisiones de diseño

El sistema se estructura alrededor del principio de **delegación de temporización al hardware**: las tareas que requieren precisión temporal estricta o actividad continua —el conteo del tiempo real y el refresco del display— se implementan en periféricos personalizados en SystemVerilog, mientras que la lógica de coordinación, la máquina de estados de modos y la interfaz de usuario residen en el firmware del procesador.

Esta decisión responde a una observación fundamental: el procesador MicroBlaze V es un recurso compartido que atiende múltiples tareas secuencialmente. Si el refresco del display o el conteo del tiempo dependieran del procesador, ambas funciones competirían por ciclos de CPU con la lógica de interfaz de usuario y la gestión de alarma, introduciendo jitter en el refresco y deriva en la base de tiempo. Al mover estas tareas al hardware, cada una opera en su propio contador autónomo, completamente independiente de la carga del procesador.

El firmware opera mediante un **bucle de sondeo (polling)**: en cada iteración lee los botones, evalúa si ocurrió un cambio de segundo en el RTC (para verificar la alarma), gestiona las transiciones de modo y despacha al manejador del modo activo. Se eligió polling sobre interrupciones por simplicidad de implementación y depuración: el flujo de ejecución es completamente lineal y predecible, y la latencia de respuesta es suficiente dado que la interacción humana ocurre a escala de decenas de milisegundos, mientras que el bucle completa cada iteración en microsegundos.

El sistema completo opera en un **único dominio de reloj de 100 MHz**, lo que elimina los cruces de dominio de reloj y sus sincronizadores, simplifica el análisis de temporización y garantiza que todos los módulos comparten una referencia de tiempo idéntica.

---

## 3. Descripción formal de interfaces de periféricos personalizados

### 3.1 RTC Controller (`rtc_controller_v1_0`)

El RTC Controller expone una interfaz AXI4-Lite esclava con bus de dirección de 4 bits (suficiente para los cuatro registros en offsets 0x00–0x0C) y bus de datos de 32 bits. Adicionalmente expone salidas funcionales directas que permiten a otros módulos consumir el tiempo sin pasar por el bus: `rtc_hours[4:0]`, `rtc_minutes[5:0]`, `rtc_seconds[5:0]` y `rtc_tick_1hz`.

### 3.2 Display Controller (`display_controller_slave_lite_v1_0`)

El Display Controller expone una interfaz AXI4-Lite esclava con bus de dirección de 4 bits y bus de datos de 32 bits. Las salidas físicas son `seg[6:0]`, `dp` y `an[3:0]`, conectadas directamente a los pines del display de la Basys3.

---

## 4. Definición de registros AXI4-Lite

### 4.1 RTC Controller — mapa de registros

| Offset | Nombre | Tipo | Bits activos | Semántica |
|---|---|---|---|---|
| `0x00` | `TIME_REG` | R | `[28:24]`=HH, `[21:16]`=MM, `[13:8]`=SS | Lectura del tiempo actual. Solo lectura; escrituras ignoradas. |
| `0x04` | `SET_REG` | W/R-echo | `[28:24]`=HH, `[21:16]`=MM | Valor a cargar cuando se activa LOAD. Lectura devuelve el último valor escrito. |
| `0x08` | `CTRL_REG` | W/R-echo | `[2]`=LOAD, `[1]`=EN, `[0]`=RST | LOAD: carga SET_REG en los contadores (se auto-limpia al ciclo siguiente). EN: habilita el conteo. RST: resetea contadores y prescaler. |
| `0x0C` | `STATUS_REG` | R | `[0]`=TICK_1HZ | Vale `1` durante exactamente 1 ciclo por segundo. |

**Semántica de lectura/escritura:**
- `TIME_REG`: escrituras no tienen efecto; el registro es actualizado exclusivamente por la lógica interna del prescaler.
- `CTRL_REG[2]` (LOAD): auto-clear. Si el software escribe `LOAD=1`, el hardware lo limpia en el ciclo siguiente. No requiere que el software limpie el bit explícitamente.
- `CTRL_REG[1]` (EN): nivel. Mientras `EN=0` el prescaler se congela sin resetear los contadores; el tiempo queda suspendido.
- `CTRL_REG[0]` (RST): nivel. Mientras `RST=1` todos los contadores y el prescaler permanecen en cero.
- Validación de rango en LOAD: si `SET_REG[28:24] > 23`, se carga `HH=0`; si `SET_REG[21:16] > 59`, se carga `MM=0`; `SS` siempre se reinicia a 0.

### 4.2 Display Controller — mapa de registros

| Offset | Nombre | Tipo | Bits activos | Semántica |
|---|---|---|---|---|
| `0x00` | `DIGITS` | W/R-echo | `[3:0]`=D0, `[7:4]`=D1, `[11:8]`=D2, `[15:12]`=D3 | Cuatro nibbles BCD. D0 = dígito derecho, D3 = dígito izquierdo. |
| `0x04` | `CTRL` | W/R-echo | `[0]`=enable, `[7:4]`=blink_mask | enable=0 apaga todos los ánodos. blink_mask: bit n hace parpadear el dígito n a ~2 Hz. |

**Semántica de lectura/escritura:**
- Ambos registros son de escritura/lectura; la lectura devuelve el último valor escrito (echo).
- `DIGITS[15:0]`: el hardware solo usa los bits [15:0]; los bits [31:16] se ignoran en escritura y se leen como 0.
- `CTRL[0]` (enable): cuando `0`, todos los ánodos se fuerzan a `1` (apagado activo-bajo) independientemente de blink_mask o del contenido de DIGITS.
- `CTRL[7:4]` (blink_mask): un `1` en el bit n hace que el dígito n alterne entre visible e invisible a ~2 Hz. Un dígito con su bit de máscara en `1` y `enable=1` parpadea; con `enable=0` permanece apagado.

---

## 5. Diagramas de estado

### 5.1 FSM de modos de operación (firmware)

```
                        btn[1] (MODE)
         ┌──────────────────────────────────────┐
         │                                      │
         ▼          btn[1]                      │
   ┌───────────┐ ──────────► ┌───────────────┐  │
   │ MODE_CLOCK│             │ MODE_STOPWATCH │  │
   └───────────┘             └───────────────┘  │
         ▲                          │ btn[1]     │
         │                          ▼            │
         │                   ┌────────────┐      │
         └─── btn[1] ────────│ MODE_ALARM │──────┘
                             └─────┬──────┘
                                   │ btn[2] (SET)
                                   ▼
                            ┌──────────────┐
                            │ MODE_SET_ALARM│
                            └──────┬───────┘
                                   │ btn[2] (confirmar)
                                   │ btn[1] (cancelar)
                                   ▼
                            vuelve a MODE_ALARM
```

**Transiciones y condiciones:**

| Estado origen | Condición | Estado destino |
|---|---|---|
| `MODE_CLOCK` | btn[1] flanco de subida | `MODE_STOPWATCH` |
| `MODE_STOPWATCH` | btn[1] flanco de subida | `MODE_ALARM` |
| `MODE_ALARM` | btn[1] flanco de subida | `MODE_CLOCK` |
| `MODE_ALARM` | btn[2] pulsado | `MODE_SET_ALARM` (campo=horas) |
| `MODE_SET_ALARM` (campo=horas) | btn[2] pulsado | `MODE_SET_ALARM` (campo=minutos) |
| `MODE_SET_ALARM` (campo=minutos) | btn[2] pulsado | `MODE_ALARM` (confirma, activa alarma) |
| `MODE_SET_ALARM` (cualquier campo) | btn[1] pulsado | `MODE_ALARM` (cancela sin guardar) |
| Cualquier modo | alarma activa + cualquier botón | cancela alarma, permanece en modo |

### 5.2 Diagrama de estados del prescaler del RTC Controller

```
      ARESETN=0 / RST=1
            │
            ▼
      ┌──────────┐
      │  RESET   │◄──────────────────────────┐
      │  cnt = 0 │                            │ ARESETN=0 / RST=1
      └────┬─────┘                            │
           │ EN=1                             │
           ▼                                  │
      ┌─────────────────────────────────────┐ │
      │  COUNTING                           │ │
      │  cnt < PRESCALER_MAX  →  cnt++      │─┘
      └──────────────┬──────────────────────┘
                     │ cnt == PRESCALER_MAX
                     ▼
               ┌──────────┐
               │   TICK   │  tick_1hz = 1 (exactamente 1 ciclo)
               │  cnt = 0 │
               └──────────┘  → vuelve a COUNTING
```

### 5.3 Diagrama de estados del multiplexor de refresco del Display Controller

```
      ARESETN=0
           │
           ▼
   ┌─────────────────┐
   │     RESET        │  refresh_counter=0, digit_select=00
   └────────┬─────────┘
            │
            ▼
   ┌─────────────────────────────────────────┐
   │  COUNTING                               │
   │  refresh_counter < 24999  →  counter++  │
   └──────────────────┬──────────────────────┘
                      │ refresh_counter == 24999
                      ▼
             ┌─────────────────┐
             │   ADVANCE       │  refresh_counter=0
             │  digit_select++ │  (cicla 00→01→10→11→00)
             └─────────────────┘  → vuelve a COUNTING
```

---

## 6. Simulación y verificación

### 6.1 Testbench del Display Controller

#### Descripción

El testbench `display_controller_tb` instancia el DUT (`display_controller_slave_lite_v1_0`) y ejerce su interfaz AXI4-Lite mediante dos tareas reutilizables: `axi_write` y `axi_read`. Ambas tareas implementan el handshake completo del protocolo —esperando `AWREADY`/`WREADY` antes de deassert de válidos, y `BVALID`/`RVALID` antes de liberar `BREADY`/`RREADY`— de manera que cada transacción es funcionalmente correcta y no asume latencias fijas. El reloj se genera con un período de 10 ns (100 MHz), equivalente al sistema real en FPGA. Un mecanismo de autochequeo con contadores `pass_count` y `fail_count` emite `[PASS]` o `[FAIL]` por cada verificación, permitiendo evaluar el resultado sin inspección manual de la forma de onda.

La simulación se ejecutó en modo Behavioral Functional en Vivado XSim. La fase inicial de 1 000 ns resolvió la infraestructura AXI; la mayor parte del tiempo de simulación fue necesaria para el Test 3, que requiere avanzar 30 000 ciclos de reloj para que el contador de refresco (`REFRESH_COUNT = 25 000`) complete al menos un ciclo completo y active un ánodo.

#### Resultados

| # | Nombre del test | Condición verificada | Valor esperado | Resultado |
|---|---|---|---|---|
| 1 | Registro DIGITS (0x00) | `read_val == 0x00001234` | `0x00001234` | **PASS** |
| 2 | Registro CTRL (0x04) | `read_val == 0x00000001` | `0x00000001` | **PASS** |
| 3 | Display activo | `an != 4'b1111` | Al menos un ánodo activo | **PASS** |
| 4a | Display deshabilitado — ánodos | `an == 4'b1111` | `4'b1111` | **PASS** |
| 4b | Display deshabilitado — segmentos | `seg == 7'b1111111` | `7'b1111111` | **PASS** |
| 5 | Dígitos 5678 almacenados | `read_val == 0x00008765` | `0x00008765` | **PASS** |
| 6 | Máscara de parpadeo dígito 0 | `(read_val & 0xF0) == 0x10` | `0x10` en bits `[7:4]` | **PASS** |
| 7 | Punto decimal apagado | `dp == 1'b1` | `1'b1` (activo-bajo) | **PASS** |
| 8 | Reset restablece DIGITS | `read_val == 0x00000000` | `0x00000000` | **PASS** |
| 9 | Dígitos 0000 — segmento correcto | `seg == 7'b1000000` | `7'b1000000` (dígito '0') | **PASS** |

**Totales: 10 PASS / 0 FAIL**

#### Análisis de la forma de onda

<!-- IMAGEN: Forma de onda del testbench del Display Controller mostrando transacciones AXI4-Lite -->

La captura corresponde a la ventana temporal entre 302 000 ns y 303 500 ns, durante la cual se ejecutan al menos dos transacciones AXI completas.

`clk` permanece en alto durante todo el intervalo visible, consistente con un reloj de 10 ns cuyo período es mucho menor que la escala del zoom aplicado. `resetn` se observa en alto en la mayor parte del intervalo, con un pulso en bajo cerca de los 303 000 ns correspondiente al Test 8. `awaddr[3:0]` presenta dos valores alternados: `0x4` (registro CTRL) y `0x0` (registro DIGITS). `awvalid` exhibe pulsos cortos con `awready` en alto permanentemente, indicando que el handshake de escritura se completa en un único ciclo de latencia. `wdata[31:0]` muestra `0x00000011` antes del reset (escritura del Test 6 con enable=1 y blink_mask=0x1) y `0x00000000` después. `wstrb[3:0]` permanece en `0xF`, habilitando todos los bytes. `bvalid` y `bresp` confirman respuesta OKAY en todos los casos.

#### Análisis

**Protocolo AXI4-Lite.** El comportamiento es consistente con la especificación: los canales AW, W y B operan de forma independiente y los handshakes se completan correctamente. La latencia de escritura es de un ciclo cuando maestro y esclavo están listos simultáneamente.

**Contador de refresco.** El Test 3 requirió avanzar 30 000 ciclos para observar un ánodo activo, coherente con `REFRESH_COUNT = 25 000`: después de 25 000 ciclos `digit_select` avanza por primera vez. El margen de 5 000 ciclos adicionales garantiza que la verificación no depende de la fase inicial del contador.

**Limitaciones del testbench.** Los Tests 6 y 7 verifican la configuración del registro de parpadeo y el estado de `dp`, pero no el comportamiento dinámico del parpadeo a ~2 Hz, que requeriría simular 50 000 000 ciclos. Esta validación se delega a la demostración en hardware. Tampoco se incluyen pruebas de valores BCD inválidos (`4'hA`–`4'hF`), aceptable dado que el software garantiza enviar únicamente valores 0–9.

---

### 6.2 Testbench del RTC Controller

#### Descripción

El testbench `tb_rtc_controller.sv` verifica el comportamiento funcional completo del RTC Controller mediante transacciones AXI4-Lite sintetizadas en el simulador. Utiliza un prescaler acelerado (`SIM_PRESC = 99`, es decir 100 ciclos de reloj por tick en lugar de 100 000 000) para que los segundos simulados ocurran en nanosegundos, haciendo la verificación de tiempo real práctica. El testbench mantiene dos contadores globales (`total_tests` y `failed_tests`); cada caso de prueba escribe un valor esperado, realiza la operación sobre el DUT vía AXI, lee el resultado, lo compara y, si no coincide, incrementa `failed_tests` y emite `$error`. Al final imprime el veredicto global.

El testbench implementa el handshake AXI4-Lite completo en sus tareas de escritura y lectura: presenta `AWADDR`/`WDATA` con `VALID` activo, espera `READY` del esclavo y verifica la respuesta antes de continuar al siguiente test. Esto garantiza que cada transacción es funcionalmente correcta y que los resultados reflejan el comportamiento real del protocolo, no suposiciones sobre latencias fijas.

#### Casos de prueba ejecutados

**T0 — Reset inicial.** Se fuerza `aresetn=0` durante varios ciclos y se libera. Se lee `TIME_REG` via AXI y se verifica que valga `0x00000000`, confirmando que todos los contadores y el prescaler arrancan en cero.

**T1 — Carga de tiempo (13:45).** Se escribe `SET_REG = 0x0D2D0000` (HH=13 en bits [28:24], MM=45 en bits [21:16]) y se activan `LOAD|EN` en `CTRL_REG`. Se verifican tres condiciones independientes: `TIME_REG == 0x0D2D0000`, `rtc_hours == 0x0D` y `rtc_minutes == 0x2D`. Confirma tanto el acceso AXI como las salidas directas de hardware.

**T2 — Avance temporal correcto.** Tras configurar 13:45, se esperan exactamente 3 ticks del prescaler simulado. Se verifica `TIME_REG == 0x0D2D0300` (HH y MM intactos, SS=3). Confirma que el prescaler genera ticks correctamente y que la cadena de contadores incrementa SS sin afectar los campos superiores.

**T3 — Wrap de segundos a minutos.** Partiendo de 00:00:00, se esperan 60 ticks. Se verifica `TIME_REG == 0x00010000` (HH=0, MM=1, SS=0). Confirma el desbordamiento correcto de la cadena SS→MM.

**T4 — Validación de rango en LOAD.** Se escribe `SET_REG` con HH=31 (fuera de rango, máximo 23). Se activa `LOAD`. El resultado leído es `0x00000000`, confirmando que la lógica de clamping rechaza el valor y carga HH=0.

**T5 — Congelación con EN=0.** Se configura el RTC en un tiempo conocido, se escribe `EN=0` en `CTRL_REG`, se esperan varios ticks y se verifica que `TIME_REG` no haya cambiado. Confirma que el prescaler se detiene limpiamente sin resetear los contadores.

**T6 — Auto-clear del bit LOAD.** Después de una operación de carga, se lee `CTRL_REG` y se verifica que el bit LOAD (bit 2) haya vuelto a 0 automáticamente, quedando solo `EN=1` (valor `0x00000002`). Previene que el hardware recargue los contadores en cada ciclo si el software olvida limpiar el bit.

**T7 — Wrap de horas (23:59 → 00:00).** Se configura el RTC en 23:59:00 y se esperan 61 ticks. El resultado esperado es `0x00000100` (HH=0, MM=0, SS=1). Confirma el wrap-around completo de la cadena HH:MM:SS.

**T8 — Pulso tick_1hz de un solo ciclo.** Se muestrea `rtc_tick_1hz` en el ciclo exacto en que debería estar activo y en el ciclo siguiente. Se verifica que en el primero vale 1 y en el segundo vale 0. Confirma que el pulso de sincronización tiene exactamente 1 ciclo de duración, crítico para que una ISR o lógica de comparación no lo procese más de una vez.

#### Resultado

```
RESULTADO: 11/11 tests pasaron
>>> GLOBAL PASS <
Tiempo total de simulación: 133,510 ns
```

Once aserciones pasadas sin fallo. La simulación corre en aproximadamente 133 µs de tiempo simulado, equivalente a varios minutos de operación real comprimidos por el prescaler acelerado. El veredicto `GLOBAL PASS` indica que el módulo es funcionalmente correcto y está listo para síntesis con `PRESCALER_MAX = 100_000_000 - 1`.

#### Análisis de la forma de onda

<img src="https://gitlab.com/grupo034420017/proyecto4/-/raw/master/doc/imágenes/rtc_controller_tb.png?ref_type=heads" width="650">

En la captura se identifican claramente: `rtc_hours` y `rtc_minutes` con transiciones en los puntos donde ocurren T1, T5 y T7, correspondiendo a la progresión temporal esperada. `rtc_tick_1hz` presenta oscilación densa a lo largo de toda la simulación, confirmando que el prescaler genera ticks continuos mientras `EN=1`. `total_tests` avanza de 5 → 7 → 9 → 11 en los puntos de verificación visibles. `failed_tests` permanece en `0x00000000` durante toda la simulación. `rdata` muestra los valores devueltos por las lecturas AXI, incluyendo `0x0D2D0300` (T2) y `0x00000002` (T6).

#### Análisis

**Cobertura funcional.** Los ocho casos de prueba cubren todos los caminos críticos del módulo: reset, carga de tiempo, avance de contadores, wrap-around en cada nivel de la cadena (SS→MM→HH), validación de rango, detención del conteo, auto-clear del bit LOAD y duración exacta del pulso tick. Esto representa una cobertura funcional completa de la especificación del periférico.

**Prescaler acelerado.** El uso de `SIM_PRESC = 99` en lugar de `PRESCALER_MAX = 99_999_999` reduce el tiempo de simulación por un factor de 1 000 000, haciendo factible verificar varios minutos de operación del reloj en microsegundos de simulación. El parámetro se restaura al valor de producción antes de síntesis; el testbench opera sobre el parámetro `SIM_PRESC` para no interferir con el archivo de síntesis.

**Verificación de salidas directas.** El T1 verifica no solo la respuesta AXI (`TIME_REG`) sino también las salidas directas `rtc_hours` y `rtc_minutes`. Esto es relevante porque estas señales son las que se usarían para interconexión hardware directa con otros módulos sin pasar por el bus, y su corrección no puede inferirse solo de la lectura por AXI.

---

## 7. Resultados funcionales en hardware

### 7.1 Modo reloj

El display muestra el tiempo en formato HH:MM con actualización cada segundo. Los LEDs indican el estado de la alarma y el pulso de segundos. La configuración de hora mediante los botones produce parpadeo visual de confirmación.

### 7.2 Modo cronómetro

El display muestra el tiempo en formato SS.CC. Los botones de start/stop/reset funcionan correctamente. El cronómetro se congela al llegar a 99.99 y no desborda.

### 7.3 Modo alarma y activación

La alarma se activa automáticamente cuando el tiempo del RTC coincide con la hora programada en el instante en que los segundos valen 0. El buzzer genera un tono de 5 kHz durante 60 segundos o hasta que se presione cualquier botón. Los LEDs parpadean en sincronía con el segundo durante la alarma activa.

### 7.4 Operación simultánea

El reloj continúa avanzando con precisión durante el uso del cronómetro y durante la activación de la alarma, confirmando que la base de tiempo en hardware es independiente de la carga del procesador.

---

## 8. Análisis de recursos y timing

<!-- INSERTAR: tabla del Utilization Report (LUTs, FFs, BRAMs, DSPs totales y por módulo custom) -->
<!-- INSERTAR: Timing Summary — WNS, frecuencia máxima alcanzada, ruta crítica si WNS < 2ns -->

---

## 9. Análisis crítico

### 9.1 Logros

El sistema cumple todas las especificaciones funcionales definidas: reloj de tiempo real, alarma configurable con activación automática y auto-cancelación, cronómetro con start/stop/reset, y retroalimentación visual y audible. Los dos periféricos personalizados (RTC Controller y Display Controller) superan la verificación formal con 21 tests en total (11 del RTC y 10 del Display), todos con resultado PASS.

### 9.2 Limitaciones conocidas

**Precisión del cronómetro.** Al llevar el conteo de centésimas en software con un retardo calibrado (`delay_cycles(80000)`), la base de tiempo del cronómetro no es tan estable como la del reloj: el trabajo realizado en cada iteración del bucle (escritura al display, lectura de botones) añade una pequeña deriva acumulativa. Para una aplicación deportiva o de laboratorio se requeriría un contador de centésimas en hardware.

**Sin persistencia entre reinicios.** El RTC no tiene memoria no volátil; al encender la tarjeta siempre parte de la hora inicial configurada en el firmware (12:00). Una mejora futura podría sincronizar la hora via UART con una PC.

**Interrupt Controller sin uso.** El AXI Interrupt Controller queda instanciado como infraestructura del MicroBlaze V pero el firmware no registra ISRs. Migrar a un esquema de interrupciones permitiría reducir la latencia de respuesta a eventos y liberar ciclos de CPU durante la espera.

### 9.3 Problemas encontrados y solución

**Bit GENT del AXI Timer.** Durante el desarrollo, el buzzer no producía señal de salida a pesar de que los registros del timer mostraban valores correctos. La causa fue la omisión del bit GENT (bit 2 de TCSR0/TCSR1) en los valores escritos, que es el encargado de enrutar la señal `GenerateOut` hacia el pin de salida. Sin GENT activo, el contador opera internamente pero la señal no llega al pin. La solución fue incluir explícitamente los valores `0x00000236`/`0x00000296` que activan GENT junto con los bits de habilitación.

**Configuración single-ended del Clocking Wizard.** En la Basys3 el oscilador de 100 MHz está conectado con una señal single-ended (no diferencial). Al instanciar el Clocking Wizard con la configuración por defecto (que puede asumir entrada diferencial), la síntesis generaba advertencias y el reloj no cerraba timing correctamente. La solución fue seleccionar explícitamente la opción single-ended en la configuración del IP.