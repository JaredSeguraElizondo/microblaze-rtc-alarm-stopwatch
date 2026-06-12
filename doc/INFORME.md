# Proyecto 04: Reloj digital embebido con Microblaze V Sistema de Alarma y Cronómetro.

## Investigación previa


# Simulación y verificación del Display Controller

## Descripción del testbench

El testbench `display_controller_tb` instancia el DUT (`display_controller_slave_lite_v1_0`) y ejerce su interfaz AXI4-Lite mediante dos tareas reutilizables: `axi_write` y `axi_read`. Ambas tareas implementan el handshake completo del protocolo —esperando `AWREADY`/`WREADY` antes de deassert de válidos, y `BVALID`/`RVALID` antes de liberar `BREADY`/`RREADY`— de manera que cada transacción es funcionalmente correcta y no asume latencias fijas. El reloj se genera con un período de 10 ns (100 MHz), equivalente al sistema real en FPGA. Un mecanismo de autochequeo con contadores `pass_count` y `fail_count` emite `[PASS]` o `[FAIL]` por cada verificación, permitiendo evaluar el resultado sin inspección manual de la forma de onda.

La simulación se ejecutó en modo *Behavioral Functional* en Vivado XSim. La fase inicial de 1 000 ns resolvió la infraestructura AXI; la mayor parte del tiempo de simulación (100 ms de tiempo simulado) fue necesaria para el Test 3, que requiere avanzar 30 000 ciclos de reloj para que el contador de refresco (`REFRESH_COUNT = 25 000`) complete al menos un ciclo completo y active un ánodo.

---

## Resultados de la simulación

La tabla siguiente resume cada caso de prueba con su condición de verificación, el valor esperado, el valor obtenido en simulación y el resultado del autochequeo.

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

**Totales: 10 PASS / 0 FAIL.**

---

## Análisis de la forma de onda

<img src="https://gitlab.com/grupo034420017/proyecto4/-/raw/testing/doc/im%C3%A1genes/tb_display_controller_waveform.png" width="550">

> *Figura. Forma de onda, mostrando dos transacciones AXI4-Lite consecutivas.*

La captura corresponde a la ventana temporal entre 302 000 ns y 303 500 ns, durante la cual se ejecutan al menos dos transacciones AXI completas. A continuación se describe cada señal observada.

**`clk`** permanece en alto durante todo el intervalo visible, lo cual es consistente con un reloj de 10 ns cuyo período es mucho menor que la escala temporal del zoom aplicado; a esta escala los flancos individuales no son discernibles.

**`resetn`** se observa en alto en la mayor parte del intervalo, con un pulso en bajo visible cerca de los 303 000 ns. Este pulso corresponde al reset activo del Test 8, donde el testbench fuerza `resetn = 0` por cinco ciclos antes de reanudar. La transición de regreso a alto marca el momento en que los registros internos quedan en cero y la FSM AXI vuelve al estado `Idle`.

**`awaddr[3:0]`** presenta dos valores alternados: `0x4` y `0x0`. El valor `0x4` corresponde a escrituras sobre el registro CTRL (offset `0x04`), y `0x0` a escrituras sobre DIGITS (offset `0x00`). La transición entre ambos valores coincide con el cambio de test en el flujo del testbench.

**`awvalid`** exhibe pulsos cortos y bien definidos, con `awready` permaneciendo en alto prácticamente todo el tiempo. Esto indica que la FSM de escritura del esclavo AXI estaba en el estado `Waddr` (listo para recibir dirección) antes de que el maestro presentara la transacción, por lo que el handshake se completa en un único ciclo de latencia. Este comportamiento es el esperado para un esclavo AXI4-Lite sin transacciones pendientes.

**`wdata[31:0]`** muestra el valor `0x00000000` en la sección central del intervalo, seguido de `0x00000011` antes del reset, y regresa a `0x00000000` después. El dato `0x00000011` corresponde a la escritura del Test 6 sobre CTRL con `enable=1` y `blink_mask = 0x1` en bits `[7:4]`. El retorno a cero en `wdata` post-reset es consistente con la inicialización del registro `slv_reg1` que realiza la FSM al detectar `ARESETN = 0`.

**`wstrb[3:0]`** permanece en `0xF` durante todo el intervalo, lo que indica que el testbench habilita todos los bytes en cada escritura. Esto es correcto para datos de 32 bits donde todos los bytes son significativos.

**`wvalid`** y **`wready`** aparecen simultáneamente activos en los mismos pulsos que `awvalid`, confirmando que el testbench presenta dirección y dato en el mismo ciclo. La FSM del esclavo acepta esta modalidad (*write address and data in same cycle*) sin requerir el estado intermedio `Wdata`, lo que resulta en la respuesta `bvalid` inmediatamente a continuación.

**`bvalid`** presenta pulsos cortos alineados con el fin de cada escritura, y **`bready`** del testbench está activo durante esos mismos pulsos, completando el canal de respuesta en un ciclo. **`bresp[1:0]`** permanece en `0x0` (OKAY) en todo momento, confirmando que no hubo errores en ninguna transacción de escritura.

**`araddr[3:0]`** y **`arvalid`** muestran el mismo patrón alternado entre `0x0` y `0x4` que las señales de escritura, correspondiendo a las lecturas de verificación realizadas por `axi_read` después de cada escritura.

---

## Análisis 

**Protocolo AXI4-Lite.** El comportamiento observado en la forma de onda es consistente con la especificación AXI4-Lite: los canales de escritura (AW, W, B) y lectura (AR, R) operan de forma independiente y los handshakes se completan correctamente. La latencia de escritura es de un ciclo cuando maestro y esclavo están listos simultáneamente, lo cual coincide con la implementación de la FSM de escritura que pasa directamente de `Waddr` a la generación de `bvalid` cuando `AWVALID`, `AWREADY` y `WVALID` son simultáneos.

**Contador de refresco.** El Test 3 requirió avanzar 30 000 ciclos de simulación para observar un ánodo activo. Esto es coherente con `REFRESH_COUNT = 25 000`: después de 25 000 ciclos `digit_select` avanza por primera vez, activando el ánodo correspondiente. El margen de 5 000 ciclos adicionales garantiza que la verificación no depende de la fase inicial del contador.

**Reset.** El Test 8 verifica que `slv_reg0` queda en cero tras reset. Esto implica que la FSM AXI maneja el reset de los registros de usuario correctamente, cosa que se observa en la forma de onda como el pulso en bajo de `resetn` seguido por `wdata = 0x00000000` en la lectura subsecuente. No se verificó explícitamente el estado de `an` y `seg` inmediatamente después del reset —antes de que la FSM alcance el estado `Waddr`— lo cual podría ser un caso de prueba adicional en una iteración futura del testbench.

**Parpadeo y temporización larga.** Los Tests 6 y 7 verifican la configuración del registro de parpadeo y el estado de `dp`, pero no verifican el comportamiento dinámico del parpadeo en tiempo real (la alternancia de `blink_state` a ~2 Hz requeriría simular 50 000 000 ciclos, equivalentes a 500 ms). Esta limitación es práctica: validar el valor del registro y la permanencia de `dp = 1` es suficiente para confirmar la lógica combinacional; la validación del parpadeo visual se delega a la demostración en hardware.

**Cobertura funcional.** Los nueve casos de prueba cubren los caminos más relevantes: escritura y lectura de ambos registros activos, habilitación y deshabilitación del display, decodificación del dígito '0', máscara de parpadeo, punto decimal y comportamiento de reset. No se incluyen pruebas de valores BCD inválidos (`4'hA`–`4'hF`), lo cual es aceptable dado que el software de aplicación garantiza enviar únicamente valores 0–9 en condiciones normales de operación.
