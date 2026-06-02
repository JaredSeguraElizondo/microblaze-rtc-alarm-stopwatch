// =============================================================================
// rtc_controller_v1_0_S_AXI.sv
// Interfaz AXI4-Lite + lógica funcional del RTC Controller
//
// Mapa de registros (offsets):
//   0x00  TIME_REG   [R]   [28:24]=HH, [21:16]=MM, [13:8]=SS
//   0x04  SET_REG    [W]   [28:24]=HH, [21:16]=MM
//   0x08  CTRL_REG   [W]   [2]=LOAD, [1]=EN, [0]=RST
//   0x0C  STATUS_REG [R]   [0]=TICK_1HZ (pulso de 1 ciclo por segundo)
//
// Parámetros de síntesis:
//   C_S_AXI_DATA_WIDTH : ancho del bus de datos (32 bits)
//   C_S_AXI_ADDR_WIDTH : bits de dirección necesarios para 4 registros = 4
// =============================================================================

`timescale 1ns / 1ps

module rtc_controller_v1_0_S_AXI #(
    parameter integer C_S_AXI_DATA_WIDTH = 32,
    parameter integer C_S_AXI_ADDR_WIDTH = 4        // cubre offsets 0x00–0x0C
)(
    // --- Señales AXI4-Lite Slave ---
    input  logic                               S_AXI_ACLK,
    input  logic                               S_AXI_ARESETN,

    // Write address channel
    input  logic [C_S_AXI_ADDR_WIDTH-1:0]     S_AXI_AWADDR,
    input  logic [2:0]                         S_AXI_AWPROT,
    input  logic                               S_AXI_AWVALID,
    output logic                               S_AXI_AWREADY,

    // Write data channel
    input  logic [C_S_AXI_DATA_WIDTH-1:0]     S_AXI_WDATA,
    input  logic [(C_S_AXI_DATA_WIDTH/8)-1:0] S_AXI_WSTRB,
    input  logic                               S_AXI_WVALID,
    output logic                               S_AXI_WREADY,

    // Write response channel
    output logic [1:0]                         S_AXI_BRESP,
    output logic                               S_AXI_BVALID,
    input  logic                               S_AXI_BREADY,

    // Read address channel
    input  logic [C_S_AXI_ADDR_WIDTH-1:0]     S_AXI_ARADDR,
    input  logic [2:0]                         S_AXI_ARPROT,
    input  logic                               S_AXI_ARVALID,
    output logic                               S_AXI_ARREADY,

    // Read data channel
    output logic [C_S_AXI_DATA_WIDTH-1:0]     S_AXI_RDATA,
    output logic [1:0]                         S_AXI_RRESP,
    output logic                               S_AXI_RVALID,
    input  logic                               S_AXI_RREADY,

    // --- Salidas funcionales del RTC (hacia otros periféricos del sistema) ---
    output logic [4:0]                         rtc_hours,    // 0–23
    output logic [5:0]                         rtc_minutes,  // 0–59
    output logic [5:0]                         rtc_seconds,  // 0–59
    output logic                               rtc_tick_1hz  // pulso de 1 ciclo/segundo
);

    // =========================================================================
    // Señales internas AXI
    // =========================================================================
    logic [C_S_AXI_ADDR_WIDTH-1:0] axi_awaddr;
    logic                           axi_awready;
    logic                           axi_wready;
    logic [1:0]                     axi_bresp;
    logic                           axi_bvalid;
    logic [C_S_AXI_ADDR_WIDTH-1:0] axi_araddr;
    logic                           axi_arready;
    logic [C_S_AXI_DATA_WIDTH-1:0] axi_rdata;
    logic [1:0]                     axi_rresp;
    logic                           axi_rvalid;

    // Handshake combinado para escritura
    logic aw_en;        // habilita latch de awaddr
    logic slv_reg_wren; // pulso de escritura efectiva al registro

    // =========================================================================
    // Registros AXI internos
    // =========================================================================
    // slv_reg0 → TIME_REG  (solo lectura desde AXI; escrito por lógica RTC)
    // slv_reg1 → SET_REG   (escritura AXI)
    // slv_reg2 → CTRL_REG  (escritura AXI, auto-clear en [2])
    // slv_reg3 → STATUS_REG (solo lectura)
    logic [C_S_AXI_DATA_WIDTH-1:0] slv_reg1; // SET_REG
    logic [C_S_AXI_DATA_WIDTH-1:0] slv_reg2; // CTRL_REG

    // Alias de campos del SET_REG
    logic [4:0] set_hh;
    logic [5:0] set_mm;
    assign set_hh = slv_reg1[28:24];
    assign set_mm = slv_reg1[21:16];

    // Alias de bits del CTRL_REG
    logic ctrl_load, ctrl_en, ctrl_rst;
    assign ctrl_load = slv_reg2[2];
    assign ctrl_en   = slv_reg2[1];
    assign ctrl_rst  = slv_reg2[0];

    // =========================================================================
    // Lógica funcional del RTC
    // =========================================================================
    // Prescaler: 100 MHz → 1 Hz exacto
    `ifdef SIM_PRESCALER
    localparam integer PRESCALER_MAX = `SIM_PRESCALER;
    `else
    localparam integer PRESCALER_MAX = 100_000_000 - 1;
    `endif

    logic [26:0] prescaler_cnt; // 27 bits cubre hasta 134,217,727 > 99,999,999
    logic        tick_1hz;      // pulso de 1 ciclo cada segundo

    logic [4:0] reg_hh;  // horas   0–23
    logic [5:0] reg_mm;  // minutos 0–59
    logic [5:0] reg_ss;  // segundos 0–59

    // Prescaler
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN || ctrl_rst) begin
            prescaler_cnt <= '0;
            tick_1hz      <= 1'b0;
        end else if (!ctrl_en) begin
            // RTC detenido: mantener estado, sin tick
            tick_1hz <= 1'b0;
        end else if (prescaler_cnt == PRESCALER_MAX) begin
            prescaler_cnt <= '0;
            tick_1hz      <= 1'b1;
        end else begin
            prescaler_cnt <= prescaler_cnt + 1'b1;
            tick_1hz      <= 1'b0;
        end
    end

    // Contadores de tiempo
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN || ctrl_rst) begin
            reg_hh <= '0;
            reg_mm <= '0;
            reg_ss <= '0;
        end else if (ctrl_load) begin
            // Carga síncrona del tiempo configurado por software
            // Validación: si el valor excede el rango, se carga 0
            reg_hh <= (set_hh <= 5'd23) ? set_hh : '0;
            reg_mm <= (set_mm <= 6'd59) ? set_mm : '0;
            reg_ss <= '0; // siempre se reinician los segundos al cargar
        end else if (tick_1hz) begin
            if (reg_ss == 6'd59) begin
                reg_ss <= '0;
                if (reg_mm == 6'd59) begin
                    reg_mm <= '0;
                    reg_hh <= (reg_hh == 5'd23) ? '0 : reg_hh + 1'b1;
                end else begin
                    reg_mm <= reg_mm + 1'b1;
                end
            end else begin
                reg_ss <= reg_ss + 1'b1;
            end
        end
    end

    // Auto-clear del bit LOAD en CTRL_REG (se limpia el ciclo siguiente al assert)
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN)
            slv_reg2 <= '0;
        else if (slv_reg_wren && (axi_awaddr[3:2] == 2'b10))
            slv_reg2 <= S_AXI_WDATA & 32'h0000_0007; // solo bits [2:0]
        else
            slv_reg2[2] <= 1'b0; // LOAD se auto-limpia
    end

    // Salidas funcionales
    assign rtc_hours    = reg_hh;
    assign rtc_minutes  = reg_mm;
    assign rtc_seconds  = reg_ss;
    assign rtc_tick_1hz = tick_1hz;

    // =========================================================================
    // Máquina de estados AXI4-Lite — Canal de escritura
    // =========================================================================

    // AW channel: latch de dirección con handshake
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            axi_awready <= 1'b0;
            aw_en       <= 1'b1;
        end else begin
            if (!axi_awready && S_AXI_AWVALID && S_AXI_WVALID && aw_en) begin
                axi_awready <= 1'b1;
                aw_en       <= 1'b0;
            end else if (S_AXI_BREADY && axi_bvalid) begin
                axi_awready <= 1'b0;
                aw_en       <= 1'b1;
            end else begin
                axi_awready <= 1'b0;
            end
        end
    end

    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN)
            axi_awaddr <= '0;
        else if (!axi_awready && S_AXI_AWVALID && S_AXI_WVALID && aw_en)
            axi_awaddr <= S_AXI_AWADDR;
    end

    // W channel: WREADY
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN)
            axi_wready <= 1'b0;
        else begin
            if (!axi_wready && S_AXI_WVALID && S_AXI_AWVALID && aw_en)
                axi_wready <= 1'b1;
            else
                axi_wready <= 1'b0;
        end
    end

    assign slv_reg_wren = axi_wready && S_AXI_WVALID && axi_awready && S_AXI_AWVALID;

    // Escritura a SET_REG (offset 0x04, axi_awaddr[3:2] == 2'b01)
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN)
            slv_reg1 <= '0;
        else if (slv_reg_wren && (axi_awaddr[3:2] == 2'b01))
            slv_reg1 <= S_AXI_WDATA;
    end
    // Nota: CTRL_REG (slv_reg2) se escribe en bloque propio arriba para manejar auto-clear

    // B channel: respuesta de escritura
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            axi_bvalid <= 1'b0;
            axi_bresp  <= 2'b00;
        end else begin
            if (axi_awready && S_AXI_AWVALID && !axi_bvalid && axi_wready && S_AXI_WVALID) begin
                axi_bvalid <= 1'b1;
                axi_bresp  <= 2'b00; // OKAY
            end else if (S_AXI_BREADY && axi_bvalid)
                axi_bvalid <= 1'b0;
        end
    end

    // =========================================================================
    // Máquina de estados AXI4-Lite — Canal de lectura
    // =========================================================================

    // AR channel
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            axi_arready <= 1'b0;
            axi_araddr  <= '0;
        end else begin
            if (!axi_arready && S_AXI_ARVALID) begin
                axi_arready <= 1'b1;
                axi_araddr  <= S_AXI_ARADDR;
            end else
                axi_arready <= 1'b0;
        end
    end

    // R channel: RVALID
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            axi_rvalid <= 1'b0;
            axi_rresp  <= 2'b00;
        end else begin
            if (axi_arready && S_AXI_ARVALID && !axi_rvalid) begin
                axi_rvalid <= 1'b1;
                axi_rresp  <= 2'b00; // OKAY
            end else if (axi_rvalid && S_AXI_RREADY)
                axi_rvalid <= 1'b0;
        end
    end

    // Mux de lectura: selección por offset
    // axi_araddr[3:2]: 00→TIME_REG, 01→SET_REG, 10→CTRL_REG, 11→STATUS_REG
    always_ff @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN)
            axi_rdata <= '0;
        else if (!axi_rvalid) begin
            case (axi_araddr[3:2])
                2'b00: axi_rdata <= {3'b0, reg_hh,   // [28:24]
                                     2'b0, reg_mm,    // [21:16]
                                     2'b0, reg_ss,    // [13:8]
                                     8'b0};           // [7:0] reservado
                2'b01: axi_rdata <= slv_reg1;         // SET_REG (echo)
                2'b10: axi_rdata <= slv_reg2;         // CTRL_REG (echo)
                2'b11: axi_rdata <= {31'b0, tick_1hz};// STATUS_REG
                default: axi_rdata <= '0;
            endcase
        end
    end

    // =========================================================================
    // Asignaciones de salida AXI
    // =========================================================================
    assign S_AXI_AWREADY = axi_awready;
    assign S_AXI_WREADY  = axi_wready;
    assign S_AXI_BRESP   = axi_bresp;
    assign S_AXI_BVALID  = axi_bvalid;
    assign S_AXI_ARREADY = axi_arready;
    assign S_AXI_RDATA   = axi_rdata;
    assign S_AXI_RRESP   = axi_rresp;
    assign S_AXI_RVALID  = axi_rvalid;

endmodule
