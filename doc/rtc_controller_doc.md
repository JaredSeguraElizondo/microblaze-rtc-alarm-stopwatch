# RTC Controller — Documentación de Periférico

**IP Name:** `rtc_controller_v1_0`  
**Versión:** 1.0  
**Interfaz de bus:** AXI4-Lite Slave  
**Frecuencia de operación:** 100 MHz  
**Archivos fuente:** `rtc_controller_v1_0.sv`, `rtc_controller_v1_0_S_AXI.sv`

---

## 1. Descripción General

El RTC Controller es un periférico personalizado en SystemVerilog que mantiene el tiempo actual del sistema en formato **HH:MM:SS**. Genera un tick preciso de 1 Hz a partir del clock de sistema de 100 MHz mediante un prescaler de conteo fijo. El tiempo es accesible y configurable por el procesador MicroBlaze V a través de la interfaz AXI4-Lite.

El periférico expone además señales de salida directas (`rtc_hours`, `rtc_minutes`, `rtc_tick_1hz`) para conectarse con otros periféricos del sistema — en particular el Alarm Controller — sin pasar por el bus AXI, eliminando la latencia de bus en la comparación de alarma.

---

## 2. Diagrama de Bloques

```
                    ┌─────────────────────────────────────┐
                    │         rtc_controller_v1_0          │
                    │                                      │
  S_AXI_ACLK ──────┤                                      │
  S_AXI_ARESETN ───┤   ┌────────────┐   ┌─────────────┐  ├──► rtc_hours   [4:0]
                    │   │ AXI4-Lite  │   │  Prescaler  │  ├──► rtc_minutes [5:0]
  AXI4-Lite  ───────┤──►│  Slave IF  │──►│  100MHz→1Hz │  ├──► rtc_seconds [5:0]
  (AWADDR,          │   │            │   └──────┬──────┘  ├──► rtc_tick_1hz
   WDATA,           │   │  Registros │          │tick_1hz  │
   RDATA, ...)      │   │  AXI       │   ┌──────▼──────┐  │
                    │   └────────────┘   │  Contadores │  │
                    │                    │  HH:MM:SS   │  │
                    │                    └─────────────┘  │
                    └─────────────────────────────────────┘
```

---

## 3. Parámetros de Instanciación

| Parámetro | Valor por defecto | Descripción |
|-----------|:-----------------:|-------------|
| `C_S00_AXI_DATA_WIDTH` | 32 | Ancho del bus de datos AXI (no modificar) |
| `C_S00_AXI_ADDR_WIDTH` | 4  | Bits de dirección. Cubre 4 registros en offsets 0x00–0x0C |

---

## 4. Puertos

### 4.1 Interfaz AXI4-Lite Slave (`s00_axi`)

| Puerto | Dirección | Ancho | Descripción |
|--------|-----------|-------|-------------|
| `s00_axi_aclk` | in | 1 | Clock del sistema (100 MHz) |
| `s00_axi_aresetn` | in | 1 | Reset síncrono activo en bajo |
| `s00_axi_awaddr` | in | 4 | Dirección de escritura |
| `s00_axi_awprot` | in | 3 | Protección (ignorada, se acepta cualquier valor) |
| `s00_axi_awvalid` | in | 1 | Dirección de escritura válida |
| `s00_axi_awready` | out | 1 | Periférico listo para recibir dirección |
| `s00_axi_wdata` | in | 32 | Dato a escribir |
| `s00_axi_wstrb` | in | 4 | Byte enables (strobe) |
| `s00_axi_wvalid` | in | 1 | Dato de escritura válido |
| `s00_axi_wready` | out | 1 | Periférico listo para recibir dato |
| `s00_axi_bresp` | out | 2 | Respuesta de escritura (siempre OKAY = 2'b00) |
| `s00_axi_bvalid` | out | 1 | Respuesta válida |
| `s00_axi_bready` | in | 1 | Master listo para recibir respuesta |
| `s00_axi_araddr` | in | 4 | Dirección de lectura |
| `s00_axi_arprot` | in | 3 | Protección (ignorada) |
| `s00_axi_arvalid` | in | 1 | Dirección de lectura válida |
| `s00_axi_arready` | out | 1 | Periférico listo para recibir dirección de lectura |
| `s00_axi_rdata` | out | 32 | Dato leído |
| `s00_axi_rresp` | out | 2 | Respuesta de lectura (siempre OKAY = 2'b00) |
| `s00_axi_rvalid` | out | 1 | Dato de lectura válido |
| `s00_axi_rready` | in | 1 | Master listo para recibir dato |

### 4.2 Salidas Funcionales

| Puerto | Dirección | Ancho | Descripción |
|--------|-----------|-------|-------------|
| `rtc_hours` | out | 5 | Hora actual (0–23) en binario natural |
| `rtc_minutes` | out | 6 | Minuto actual (0–59) en binario natural |
| `rtc_seconds` | out | 6 | Segundo actual (0–59) en binario natural |
| `rtc_tick_1hz` | out | 1 | Pulso de 1 ciclo de duración, una vez por segundo |

> **Nota de conexión:** `rtc_hours`, `rtc_minutes` y `rtc_tick_1hz` deben conectarse directamente al Alarm Controller en el Block Design mediante señales externas al bus AXI.

---

## 5. Mapa de Registros AXI4-Lite

Dirección base asignada en Vivado Address Editor: **`0x44A0_0000`**  
Todos los registros son de 32 bits. Bits no documentados se leen como `0` y se ignoran en escritura.

### Registro 0x00 — `TIME_REG` (Solo lectura)

Devuelve el tiempo actual del RTC.

| Bits | Campo | Descripción |
|------|-------|-------------|
| [28:24] | `HH` | Hora actual (0–23) |
| [21:16] | `MM` | Minuto actual (0–59) |
| [13:8]  | `SS` | Segundo actual (0–59) |
| [7:0]   | —   | Reservado, siempre 0 |

### Registro 0x04 — `SET_REG` (Escritura / Lectura echo)

Valor a cargar en los contadores cuando se activa el bit `LOAD` en `CTRL_REG`.

| Bits | Campo | Descripción |
|------|-------|-------------|
| [28:24] | `HH` | Hora a configurar (0–23). Si excede 23, se carga 0. |
| [21:16] | `MM` | Minuto a configurar (0–59). Si excede 59, se carga 0. |

### Registro 0x08 — `CTRL_REG` (Escritura / Lectura echo)

Control del RTC. Solo los bits [2:0] tienen efecto; el resto se ignora.

| Bits | Campo | Tipo | Descripción |
|------|-------|------|-------------|
| [2] | `LOAD` | W, auto-clear | Carga `SET_REG` en los contadores. Se limpia automáticamente en el ciclo siguiente. |
| [1] | `EN`   | W | Habilita el conteo (`1` = RTC corriendo). El prescaler se detiene con `0` sin resetear el tiempo. |
| [0] | `RST`  | W | Resetea todos los contadores y el prescaler a 0. |

> **Secuencia de configuración de tiempo:**
> 1. Escribir `EN=0` en `CTRL_REG` para detener el conteo.
> 2. Escribir el valor deseado en `SET_REG`.
> 3. Escribir `LOAD=1, EN=1` en `CTRL_REG` para cargar y reanudar.

### Registro 0x0C — `STATUS_REG` (Solo lectura)

| Bits | Campo | Descripción |
|------|-------|-------------|
| [0] | `TICK_1HZ` | Vale `1` durante exactamente 1 ciclo de clock por segundo. Útil para debug o para sincronizar otros módulos vía software. |

---

## 6. Lógica Interna

### 6.1 Prescaler

Contador de 27 bits que cuenta de `0` a `99,999,999` (100,000,000 ciclos = 1 segundo a 100 MHz). Al alcanzar el máximo, reinicia a 0 y genera el pulso `tick_1hz` por exactamente 1 ciclo de clock.

```
PRESCALER_MAX = 100_000_000 - 1 = 99_999_999
Bits requeridos: ceil(log2(100_000_000)) = 27 bits
```

El prescaler se detiene (sin resetear) cuando `CTRL_REG[EN] = 0`, y se resetea a 0 cuando `CTRL_REG[RST] = 1` o cuando `ARESETN = 0`.

### 6.2 Contadores de Tiempo

Cadena de contadores con desbordamiento (wrap-around):

```
SS: 0 → 59 → 0  (incrementa en cada tick_1hz)
MM: 0 → 59 → 0  (incrementa cuando SS llega a 59)
HH: 0 → 23 → 0  (incrementa cuando MM llega a 59 y SS llega a 59)
```

### 6.3 Validación en LOAD

Si el software escribe un valor fuera de rango en `SET_REG`, el hardware aplica la siguiente política al ejecutar `LOAD`:

- `HH > 23` → se carga `HH = 0`
- `MM > 59` → se carga `MM = 0`
- `SS` siempre se resetea a 0 en cualquier operación `LOAD`

### 6.4 Auto-clear de LOAD

El bit `CTRL_REG[2]` (LOAD) se limpia automáticamente en el ciclo de clock siguiente al que fue escrito. Esto evita que los contadores se recarguen repetidamente si el software no limpia el bit de forma explícita.

---

## 7. Diagramas de Estado

### 7.1 Prescaler

```
         ARESETN=0 / RST=1
              │
              ▼
        ┌──────────┐
        │  RESET   │◄────────────────────────────────┐
        │  cnt = 0 │                                  │ ARESETN=0 / RST=1
        └────┬─────┘                                  │
             │ EN=1                                   │
             ▼                                        │
        ┌──────────┐  cnt < MAX         ┌─────────────┴──┐
        │ COUNTING │──────────────────► │   COUNTING     │
        │          │  cnt++             │   (continúa)   │
        └────┬─────┘                   └────────────────┘
             │ cnt == MAX
             ▼
        ┌──────────┐
        │  TICK    │ tick_1hz = 1 (1 ciclo)
        │  cnt = 0 │
        └──────────┘ → vuelve a COUNTING
```

### 7.2 Contadores HH:MM:SS

```
En cada tick_1hz:

  SS == 59 ?
  ├── Sí → SS = 0, MM == 59 ?
  │          ├── Sí → MM = 0, HH == 23 ?
  │          │          ├── Sí → HH = 0
  │          │          └── No → HH = HH + 1
  │          └── No → MM = MM + 1
  └── No → SS = SS + 1
```

---

## 8. Protocolo de Comunicación AXI4-Lite

El periférico implementa el protocolo AXI4-Lite estándar con los cinco canales requeridos. Las transacciones siguen el handshake `VALID`/`READY`:

**Escritura (3 canales):**
```
Master                          Slave (RTC)
  │── AWADDR, AWVALID ─────────►│
  │◄─ AWREADY ──────────────────│
  │── WDATA, WSTRB, WVALID ────►│
  │◄─ WREADY ───────────────────│
  │◄─ BRESP, BVALID ────────────│
  │── BREADY ──────────────────►│
```

**Lectura (2 canales):**
```
Master                          Slave (RTC)
  │── ARADDR, ARVALID ─────────►│
  │◄─ ARREADY ──────────────────│
  │◄─ RDATA, RRESP, RVALID ─────│
  │── RREADY ──────────────────►│
```

La respuesta `BRESP`/`RRESP` es siempre `2'b00` (OKAY). No se implementan respuestas de error dado que el espacio de direcciones es completamente decodificado y no existen accesos inválidos en operación normal.

---

## 9. Uso de Recursos (estimado post-síntesis)

| Recurso | Cantidad estimada |
|---------|:-----------------:|
| LUTs | ~80–120 |
| Flip-Flops | ~80–100 |
| BRAM | 0 |
| DSP | 0 |

> Valores exactos disponibles en el Utilization Report de Vivado tras síntesis.

---

## 10. Driver en C

Archivo: `sw/drivers/rtc_driver.h`

```c
#ifndef RTC_DRIVER_H
#define RTC_DRIVER_H

#include "xil_io.h"

// Dirección base asignada en el Address Editor de Vivado
#define RTC_BASE          0x44A00000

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
```

---

## 11. Historial de Cambios

| Versión | Fecha | Descripción |
|---------|-------|-------------|
| 1.0 | 2026-06 | Versión inicial. Prescaler 100MHz→1Hz, contadores HH:MM:SS, interfaz AXI4-Lite completa, salidas funcionales directas. |
