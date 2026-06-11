# Diseño Modular

# Display Controller (IP personalizada AXI4-Lite)

---

## Nombre del módulo

`display_controller_slave_lite_v1_0`  
Submódulo de lógica: `display_controller_slave_lite_v1_0_S00_AXI`

---

## Objetivo del módulo

Controlar cuatro dígitos de display 7-segmentos multiplexados desde el procesador MicroBlaze V mediante una interfaz AXI4-Lite. El software escribe los dígitos BCD y opciones de parpadeo en registros mapeados en memoria; el hardware se encarga del refresco continuo, la decodificación BCD a segmentos y la habilitación selectiva de ánodos.

---

## Entradas

| Señal | Ancho | Descripción |
|---|---|---|
| `S_AXI_ACLK` | 1 bit | Reloj del sistema (100 MHz) |
| `S_AXI_ARESETN` | 1 bit | Reset síncrono activo-bajo |
| `S_AXI_AWADDR` | 4 bits | Dirección de escritura AXI |
| `S_AXI_AWVALID` | 1 bit | Handshake: dirección de escritura válida |
| `S_AXI_WDATA` | 32 bits | Dato de escritura |
| `S_AXI_WSTRB` | 4 bits | Strobes de byte |
| `S_AXI_WVALID` | 1 bit | Dato de escritura válido |
| `S_AXI_BREADY` | 1 bit | Master listo para recibir respuesta |
| `S_AXI_ARADDR` | 4 bits | Dirección de lectura AXI |
| `S_AXI_ARVALID` | 1 bit | Dirección de lectura válida |
| `S_AXI_RREADY` | 1 bit | Master listo para recibir dato |

---

## Salidas

| Señal | Ancho | Descripción |
|---|---|---|
| `seg[6:0]` | 7 bits | Segmentos del dígito activo (activo-bajo) |
| `dp` | 1 bit | Punto decimal — siempre apagado (`1'b1`) |
| `an[3:0]` | 4 bits | Selección de ánodo (activo-bajo, 1 activo a la vez) |
| `S_AXI_AWREADY` | 1 bit | Slave listo para dirección de escritura |
| `S_AXI_WREADY` | 1 bit | Slave listo para dato |
| `S_AXI_BRESP[1:0]` | 2 bits | Respuesta de escritura (OKAY = 0) |
| `S_AXI_BVALID` | 1 bit | Respuesta válida |
| `S_AXI_ARREADY` | 1 bit | Slave listo para dirección de lectura |
| `S_AXI_RDATA[31:0]` | 32 bits | Dato de lectura |
| `S_AXI_RRESP[1:0]` | 2 bits | Respuesta de lectura |
| `S_AXI_RVALID` | 1 bit | Dato de lectura válido |

---

## Relación con otros módulos

<img src="https://gitlab.com/grupo034420017/proyecto4/-/raw/testing/doc/im%C3%A1genes/Display_Controller_Wrapper.jpeg" width="550">

El módulo recibe comandos del **software en C** ejecutando en MicroBlaze V a través del bus AXI4-Lite. El sistema operativo bare-metal escribe en `DIGITS` (0x00) el tiempo o cronómetro a mostrar, y en `CTRL` (0x04) habilita el display o activa el parpadeo de dígitos durante la configuración. Las salidas `seg`, `an` y `dp` van directamente a los pines de la FPGA conectados a los displays físicos de la tarjeta Nexys A7 / Basys 3.

---

## Funcionamiento

El módulo opera en dos capas independientes:

**Capa AXI (generada por Vivado):** dos FSMs (escritura y lectura) implementan el protocolo AXI4-Lite. Las FSMs manejan los handshakes AWVALID/AWREADY, WVALID/WREADY, BVALID/BREADY para escritura, y ARVALID/ARREADY, RVALID/RREADY para lectura. Los datos escritos por el master quedan almacenados en cuatro registros de 32 bits (`slv_reg0`…`slv_reg3`).

**Capa de usuario (añadida manualmente):** lee `slv_reg0` y `slv_reg1` y maneja dos contadores concurrentes:

- `refresh_counter` (15 bits): cuenta hasta 24 999 y cicla. Al desbordarse avanza `digit_select` en 1. Esto produce una frecuencia de refresco de ~1 kHz por dígito (4 kHz total), suficiente para que el ojo vea los cuatro dígitos simultáneamente sin parpadeo perceptible.
- `blink_counter` (26 bits): cuenta hasta 49 999 999 ciclos de 100 MHz, generando `blink_state` con toggle a aprox. 2 Hz. Cuando `blink_mask[digit_select]` está activo y `blink_state == 0`, el dígito se apaga temporalmente, produciendo el efecto de parpadeo visible durante la configuración.

En cada ciclo de refresco se selecciona el nibble BCD del dígito activo desde `slv_reg0[15:0]`, se decodifica a patrón de 7 segmentos (tabla combinacional `case`), y se activa el ánodo correspondiente con lógica activo-bajo.

---

## Diseño

### Naturaleza del módulo: IP personalizada AXI4-Lite

Vivado incluye una plantilla de IP Slave AXI4-Lite mediante **Tools → Create and Package New IP**. Esta plantilla genera automáticamente toda la infraestructura del protocolo: FSMs de handshake, registros de dirección, lógica de strobe de bytes y mux de lectura. Por ende, **solo se agrega lógica en las zonas marcadas `// Add user logic here`**, que es exactamente lo que se hizo aquí.

El archivo `display_controller.v` es el *wrapper* de nivel superior que instancia el submódulo AXI y re-expone sus puertos; este archivo no contiene lógica propia y tampoco fue modificado.

### Mapa de registros

| Offset | Nombre | Bits activos | Semántica |
|---|---|---|---|
| `0x00` | `DIGITS` | `[15:0]` | Cuatro nibbles BCD: `[3:0]`=D0 (derecha), `[7:4]`=D1, `[11:8]`=D2, `[15:12]`=D3 (izquierda) |
| `0x04` | `CTRL` | `[0]`, `[7:4]` | `[0]` = enable global; `[7:4]` = blink_mask (bit n parpadea dígito n) |
| `0x08` | — | — | reservado |
| `0x0C` | — | — | reservado |

### Contador de refresco

```
REFRESH_COUNT = 25 000
f_refresco_total = 100 MHz / 25 000 = 4 kHz
f_por_dígito     = 4 kHz / 4 = 1 kHz
```

`digit_select` (2 bits) avanza cíclicamente 00→01→10→11→00, seleccionando en cada turno el nibble BCD y el ánodo correspondiente.

### Decodificador BCD -> 7 segmentos (activo-bajo)

Tabla combinacional completa para `4'h0`…`4'hF`:

| BCD | seg[6:0] | Dígito |
|---|---|---|
| 0 | `1000000` | 0 |
| 1 | `1111001` | 1 |
| 2 | `0100100` | 2 |
| 3 | `0110000` | 3 |
| 4 | `0011001` | 4 |
| 5 | `0010010` | 5 |
| 6 | `0000010` | 6 |
| 7 | `1111000` | 7 |
| 8 | `0000000` | 8 |
| 9 | `0010000` | 9 |
| A | `0001000` | A |
| B | `0000011` | b |
| C | `1000110` | C |
| D | `0100001` | d |
| E | `0000110` | E |
| F | `0001110` | F |

Los bits de `seg` corresponden a los segmentos en orden `gfedcba` (convención estándar activo-bajo: `0` = segmento encendido).

### Lógica de parpadeo

```verilog
assign digit_visible = display_enable &&
                       !(blink_mask[digit_select] && !blink_state);
```

Si `digit_visible == 0`, tanto `seg` como `an` se fuerzan a `7'b1111111` y `4'b1111` respectivamente (todos los segmentos y ánodos apagados), efectivamente borrando ese dígito durante la mitad del ciclo de 2 Hz.

---

##  Fragmento clave del código (lógica añadida)

El código original generado por Vivado abarca desde el inicio del archivo hasta la línea `// Add user logic here`. Todo lo que sigue es la aportación del equipo:

```verilog
// --- Parámetros temporales ---
localparam REFRESH_COUNT = 25000;   // 1 kHz por dígito
reg [14:0] refresh_counter;
reg [1:0]  digit_select;
reg [3:0]  current_bcd;

wire display_enable;
wire [3:0] blink_mask;
assign display_enable = slv_reg1[0];
assign blink_mask     = slv_reg1[7:4];

// Contador de parpadeo ~2Hz
reg [25:0] blink_counter;
reg        blink_state;

always @(posedge S_AXI_ACLK) begin
    if (!S_AXI_ARESETN) begin
        blink_counter <= 0;  blink_state <= 1;
    end else begin
        if (blink_counter == 26'd49_999_999) begin
            blink_counter <= 0;  blink_state <= ~blink_state;
        end else
            blink_counter <= blink_counter + 1;
    end
end

// Multiplexor de dígitos
always @(posedge S_AXI_ACLK) begin
    if (!S_AXI_ARESETN) begin
        refresh_counter <= 0;  digit_select <= 0;
    end else begin
        if (refresh_counter == REFRESH_COUNT - 1) begin
            refresh_counter <= 0;  digit_select <= digit_select + 1;
        end else
            refresh_counter <= refresh_counter + 1;
    end
end

// Selección BCD
always @(*) begin
    case (digit_select)
        2'b00: current_bcd = slv_reg0[3:0];
        2'b01: current_bcd = slv_reg0[7:4];
        2'b10: current_bcd = slv_reg0[11:8];
        2'b11: current_bcd = slv_reg0[15:12];
        default: current_bcd = 4'b0000;
    endcase
end

wire digit_visible;
assign digit_visible = display_enable &&
                       !(blink_mask[digit_select] && !blink_state);

// Ánodos activo-bajo
assign an = !digit_visible ? 4'b1111 :
            (digit_select == 2'b00) ? 4'b1110 :
            (digit_select == 2'b01) ? 4'b1101 :
            (digit_select == 2'b10) ? 4'b1011 : 4'b0111;

// Decodificador BCD→7seg
reg [6:0] seg_reg;
always @(*) begin
    if (!digit_visible)
        seg_reg = 7'b1111111;
    else begin
        case (current_bcd)
            4'h0: seg_reg = 7'b1000000;
            // ... (tabla completa)
            default: seg_reg = 7'b1111111;
        endcase
    end
end

assign seg = seg_reg;
assign dp  = 1'b1;  // punto decimal apagado
```

---

##  Diagrama esquemático (descripción por bloques lógicos)

<img src="https://gitlab.com/grupo034420017/proyecto4/-/raw/testing/doc/im%C3%A1genes/Display_Controller_DiagramaDeFlujo.jpeg" width="550">


Ver diagrama de flujo de datos adjunto. Los bloques combinacionales clave son:

- **BCD mux**: 4 multiplexores 4:1 de 4 bits, seleccionados por `digit_select`.
- **Decodificador 7-seg**: ROM combinacional de 16 entradas × 7 bits.
- **Generador de ánodos**: lógica prioritaria que produce exactamente un cero en `an[3:0]` según `digit_select` cuando `digit_visible == 1`.
- **Lógica de visibilidad**: una compuerta AND con inversión (`enable AND NOT(blink_mask[sel] AND NOT blink_state)`).

---

##  Conexiones eléctricas en FPGA (constraints)

Ejemplo para Nexys A7 (ajustar según tarjeta):

```xdc
# Segmentos (activo-bajo)
set_property PACKAGE_PIN W7  [get_ports {seg[0]}];  # a
set_property PACKAGE_PIN W6  [get_ports {seg[1]}];  # b
set_property PACKAGE_PIN U8  [get_ports {seg[2]}];  # c
set_property PACKAGE_PIN V8  [get_ports {seg[3]}];  # d
set_property PACKAGE_PIN U5  [get_ports {seg[4]}];  # e
set_property PACKAGE_PIN V5  [get_ports {seg[5]}];  # f
set_property PACKAGE_PIN U7  [get_ports {seg[6]}];  # g
set_property PACKAGE_PIN V7  [get_ports dp];        # dp

# Ánodos (activo-bajo)
set_property PACKAGE_PIN U2  [get_ports {an[0]}];
set_property PACKAGE_PIN U4  [get_ports {an[1]}];
set_property PACKAGE_PIN V4  [get_ports {an[2]}];
set_property PACKAGE_PIN W4  [get_ports {an[3]}];

set_property IOSTANDARD LVCMOS33 [get_ports {seg[*] dp an[*]}]
```

Las señales AXI (`ACLK`, `ARESETN`, `AWADDR`, etc.) son internas al block design de Vivado y se conectan automáticamente al bus AXI Interconnect que comunica con MicroBlaze V. No requieren constraints de pines externos.
