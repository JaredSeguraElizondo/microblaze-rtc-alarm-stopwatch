// =============================================================================
// tb_rtc_controller.sv
// Testbench autoverificable del RTC Controller
//
// Estrategia:
//   - Se sobreescribe PRESCALER_MAX a 9 (10 ciclos = 1 "segundo" simulado)
//     mediante un parámetro local en el DUT. Como el parámetro está definido
//     como localparam dentro del módulo _S_AXI, se usa una macro de compilación
//     (`define) para sustituirlo en simulación.
//   - Cada test escribe por AXI, lee por AXI y compara contra el valor esperado.
//   - Fallos se reportan con $error y se cuenta el total. Al final se imprime
//     PASS o FAIL global.
//
// Cómo correr en Vivado Simulator:
//   1. Agregar tb_rtc_controller.sv al proyecto de simulación.
//   2. Definir la macro SIM_PRESCALER en las propiedades de simulación:
//      Simulation → Simulation Settings → Verilog Options →
//      Verilog Macros: SIM_PRESCALER=9
//   3. Set tb_rtc_controller como top de simulación.
//   4. Run Simulation → Run Behavioral Simulation.
// =============================================================================

`timescale 1ns / 1ps

// Prescaler acelerado: 10 ciclos = 1 "segundo" en simulación
// En síntesis real no se define SIM_PRESCALER, por lo que el módulo
// usa su localparam de 100_000_000 - 1 internamente.
// NOTA: Para que este override funcione, el módulo _S_AXI debe leer:
//   `ifdef SIM_PRESCALER
//       localparam integer PRESCALER_MAX = `SIM_PRESCALER;
//   `else
//       localparam integer PRESCALER_MAX = 100_000_000 - 1;
//   `endif
// (Ver nota al pie de este archivo)

`ifndef SIM_PRESCALER
  `define SIM_PRESCALER 9
`endif

module tb_rtc_controller;

    // =========================================================================
    // Parámetros del testbench
    // =========================================================================
    localparam CLK_PERIOD    = 10;       // 10 ns → 100 MHz
    localparam ADDR_WIDTH    = 4;
    localparam DATA_WIDTH    = 32;
    localparam SIM_PRESC     = `SIM_PRESCALER; // 10 ciclos por "segundo"

    // Offsets de registros
    localparam TIME_REG_OFF  = 4'h0;
    localparam SET_REG_OFF   = 4'h4;
    localparam CTRL_REG_OFF  = 4'h8;
    localparam STATUS_REG_OFF= 4'hC;

    // Bits de CTRL_REG
    localparam CTRL_RST  = 32'h1;
    localparam CTRL_EN   = 32'h2;
    localparam CTRL_LOAD = 32'h4;

    // =========================================================================
    // Señales del DUT
    // =========================================================================
    logic                     clk;
    logic                     aresetn;

    logic [ADDR_WIDTH-1:0]    awaddr;
    logic [2:0]               awprot;
    logic                     awvalid;
    logic                     awready;

    logic [DATA_WIDTH-1:0]    wdata;
    logic [(DATA_WIDTH/8)-1:0]wstrb;
    logic                     wvalid;
    logic                     wready;

    logic [1:0]               bresp;
    logic                     bvalid;
    logic                     bready;

    logic [ADDR_WIDTH-1:0]    araddr;
    logic [2:0]               arprot;
    logic                     arvalid;
    logic                     arready;

    logic [DATA_WIDTH-1:0]    rdata;
    logic [1:0]               rresp;
    logic                     rvalid;
    logic                     rready;

    logic [4:0]               rtc_hours;
    logic [5:0]               rtc_minutes;
    logic [5:0]               rtc_seconds;
    logic                     rtc_tick_1hz;

    // =========================================================================
    // Contadores de test
    // =========================================================================
    int total_tests  = 0;
    int failed_tests = 0;

    // =========================================================================
    // Instancia del DUT
    // =========================================================================
    rtc_controller_v1_0 #(
        .C_S00_AXI_DATA_WIDTH(DATA_WIDTH),
        .C_S00_AXI_ADDR_WIDTH(ADDR_WIDTH)
    ) dut (
        .s00_axi_aclk    (clk),
        .s00_axi_aresetn (aresetn),
        .s00_axi_awaddr  (awaddr),
        .s00_axi_awprot  (awprot),
        .s00_axi_awvalid (awvalid),
        .s00_axi_awready (awready),
        .s00_axi_wdata   (wdata),
        .s00_axi_wstrb   (wstrb),
        .s00_axi_wvalid  (wvalid),
        .s00_axi_wready  (wready),
        .s00_axi_bresp   (bresp),
        .s00_axi_bvalid  (bvalid),
        .s00_axi_bready  (bready),
        .s00_axi_araddr  (araddr),
        .s00_axi_arprot  (arprot),
        .s00_axi_arvalid (arvalid),
        .s00_axi_arready (arready),
        .s00_axi_rdata   (rdata),
        .s00_axi_rresp   (rresp),
        .s00_axi_rvalid  (rvalid),
        .s00_axi_rready  (rready),
        .rtc_hours       (rtc_hours),
        .rtc_minutes     (rtc_minutes),
        .rtc_seconds     (rtc_seconds),
        .rtc_tick_1hz    (rtc_tick_1hz)
    );

    // =========================================================================
    // Clock
    // =========================================================================
    initial clk = 0;
    always #(CLK_PERIOD/2) clk = ~clk;

    // =========================================================================
    // Tareas AXI
    // =========================================================================

    // --- Escritura AXI (dirección + dato simultáneos, luego espera respuesta) ---
    task automatic axi_write(input logic [ADDR_WIDTH-1:0] addr,
                             input logic [DATA_WIDTH-1:0] data);
        // Presentar dirección y dato simultáneamente (AXI4-Lite permite esto)
        @(posedge clk); #1;
        awaddr  = addr;
        awprot  = 3'b000;
        awvalid = 1'b1;
        wdata   = data;
        wstrb   = 4'hF;
        wvalid  = 1'b1;
        bready  = 1'b1;

        // Esperar AWREADY y WREADY
        fork
            begin : wait_aw
                wait(awready); @(posedge clk);
                awvalid = 1'b0;
            end
            begin : wait_w
                wait(wready); @(posedge clk);
                wvalid = 1'b0;
            end
        join

        // Esperar respuesta BVALID
        wait(bvalid); @(posedge clk); #1;
        bready = 1'b0;
    endtask

    // --- Lectura AXI ---
    task automatic axi_read(input  logic [ADDR_WIDTH-1:0] addr,
                            output logic [DATA_WIDTH-1:0] data);
        @(posedge clk); #1;
        araddr  = addr;
        arprot  = 3'b000;
        arvalid = 1'b1;
        rready  = 1'b1;

        wait(arready); @(posedge clk); #1;
        arvalid = 1'b0;

        wait(rvalid); @(posedge clk); #1;
        data   = rdata;
        rready = 1'b0;
    endtask

    // --- Check con autoreporte ---
    task automatic check(input string  test_name,
                         input logic [DATA_WIDTH-1:0] got,
                         input logic [DATA_WIDTH-1:0] expected);
        total_tests++;
        if (got !== expected) begin
            $error("[FAIL] %s | got=0x%08X | expected=0x%08X", test_name, got, expected);
            failed_tests++;
        end else begin
            $display("[PASS] %s | valor=0x%08X", test_name, got);
        end
    endtask

    // --- Esperar N ticks del prescaler acelerado (N "segundos" simulados) ---
    task automatic wait_seconds(input int n);
        // Cada "segundo" = SIM_PRESC+1 ciclos de clock
        repeat(n * (SIM_PRESC + 1) + 2) @(posedge clk);
    endtask

    // =========================================================================
    // Secuencia de tests
    // =========================================================================
    logic [DATA_WIDTH-1:0] rd_data;
    logic [4:0] exp_hh;
    logic [5:0] exp_mm, exp_ss;
    logic [DATA_WIDTH-1:0] expected_word;

    initial begin
        // ------------------------------------------------------------------
        // Inicialización de señales AXI en idle
        // ------------------------------------------------------------------
        aresetn = 1'b0;
        awvalid = 1'b0; awaddr = '0; awprot = '0;
        wvalid  = 1'b0; wdata  = '0; wstrb  = '0;
        bready  = 1'b0;
        arvalid = 1'b0; araddr = '0; arprot = '0;
        rready  = 1'b0;

        // ------------------------------------------------------------------
        // TEST 0: Reset — todos los contadores deben quedar en 0
        // ------------------------------------------------------------------
        repeat(5) @(posedge clk);
        aresetn = 1'b1;
        repeat(3) @(posedge clk);

        axi_read(TIME_REG_OFF, rd_data);
        // Esperado: HH=0, MM=0, SS=0 → palabra = 0x00000000
        check("T0 Reset: TIME_REG = 0", rd_data, 32'h00000000);

        // ------------------------------------------------------------------
        // TEST 1: Configurar tiempo 13:45 y verificar lectura
        // ------------------------------------------------------------------
        // HH=13 (0x0D), MM=45 (0x2D)
        // SET_REG: [28:24]=0x0D, [21:16]=0x2D → 0x0D2D0000
        axi_write(CTRL_REG_OFF, CTRL_RST);                     // reset
        axi_write(SET_REG_OFF,  32'h0D2D_0000);                // HH=13, MM=45
        axi_write(CTRL_REG_OFF, CTRL_LOAD | CTRL_EN);          // cargar y habilitar

        repeat(3) @(posedge clk); // tiempo de estabilización
        axi_read(TIME_REG_OFF, rd_data);

        // TIME_REG: [28:24]=13=0x0D, [21:16]=45=0x2D, [13:8]=0 (SS)
        // Palabra esperada: 0x0D2D0000
        check("T1 Set 13:45: HH y MM correctos", rd_data, 32'h0D2D_0000);

        // Verificar salidas directas también
        check("T1 rtc_hours = 13",   {27'b0, rtc_hours},   32'd13);
        check("T1 rtc_minutes = 45", {26'b0, rtc_minutes}, 32'd45);

        // ------------------------------------------------------------------
        // TEST 2: El RTC avanza correctamente — esperar 3 "segundos"
        // ------------------------------------------------------------------
        wait_seconds(3);
        axi_read(TIME_REG_OFF, rd_data);
        exp_ss = 6'd3;
        expected_word = {3'b0, 5'd13, 2'b0, 6'd45, 2'b0, exp_ss, 8'b0};
        check("T2 Avance 3s: SS=3, HH y MM intactos", rd_data, expected_word);

        // ------------------------------------------------------------------
        // TEST 3: Wrap-around de segundos → incremento de minutos
        // ------------------------------------------------------------------
        // Configurar 00:00:57 → esperar 3s → debe quedar 00:01:00
        axi_write(CTRL_REG_OFF, CTRL_RST);
        axi_write(SET_REG_OFF,  32'h0000_0000); // HH=0, MM=0
        axi_write(CTRL_REG_OFF, CTRL_LOAD | CTRL_EN);

        // Avanzar manualmente 57 segundos esperando ticks
        wait_seconds(60); // 60 "segundos" simulados → MM debe ser 1, SS=0
        axi_read(TIME_REG_OFF, rd_data);
        expected_word = {3'b0, 5'd0, 2'b0, 6'd1, 2'b0, 6'd0, 8'b0};
        check("T3 Wrap SS→MM: 00:01:00", rd_data, expected_word);

        // ------------------------------------------------------------------
        // TEST 4: Validación de rango — HH=31 (inválido), debe quedar HH=0
        // ------------------------------------------------------------------
        axi_write(CTRL_REG_OFF, CTRL_RST);
        axi_write(SET_REG_OFF,  32'h1F00_0000); // HH=31 (> 23, inválido)
        axi_write(CTRL_REG_OFF, CTRL_LOAD | CTRL_EN);

        repeat(3) @(posedge clk);
        axi_read(TIME_REG_OFF, rd_data);
        // HH debe cargarse como 0 por validación de rango
        check("T4 HH inválido (31) → HH=0", (rd_data >> 24) & 32'h1F, 32'd0);

        // ------------------------------------------------------------------
        // TEST 5: EN=0 detiene el conteo sin resetear
        // ------------------------------------------------------------------
        axi_write(CTRL_REG_OFF, CTRL_RST);
        axi_write(SET_REG_OFF,  32'h0A1E_0000); // HH=10, MM=30
        axi_write(CTRL_REG_OFF, CTRL_LOAD | CTRL_EN);

        wait_seconds(2); // avanzar 2 segundos
        axi_write(CTRL_REG_OFF, 32'h0);  // EN=0: detener sin reset

        axi_read(TIME_REG_OFF, rd_data);
        logic [DATA_WIDTH-1:0] snapshot;
        snapshot = rd_data;

        wait_seconds(5); // esperar 5 más sin EN
        axi_read(TIME_REG_OFF, rd_data);
        check("T5 EN=0 congela el tiempo", rd_data, snapshot);

        // ------------------------------------------------------------------
        // TEST 6: Auto-clear de LOAD — CTRL_REG[2] debe valer 0 tras 1 ciclo
        // ------------------------------------------------------------------
        axi_write(CTRL_REG_OFF, CTRL_RST);
        axi_write(SET_REG_OFF,  32'h0509_0000); // HH=5, MM=9
        axi_write(CTRL_REG_OFF, CTRL_LOAD | CTRL_EN); // LOAD=1

        @(posedge clk); @(posedge clk); // 2 ciclos después
        axi_read(CTRL_REG_OFF, rd_data);
        // LOAD debe haberse limpiado; solo EN=1 debe persistir
        check("T6 Auto-clear LOAD: CTRL_REG = EN only", rd_data & 32'h7, CTRL_EN);

        // ------------------------------------------------------------------
        // TEST 7: Wrap-around de horas — 23:59 → 00:00
        // ------------------------------------------------------------------
        axi_write(CTRL_REG_OFF, CTRL_RST);
        axi_write(SET_REG_OFF,  32'h172B_0000); // HH=23, MM=43 (0x17=23, 0x2B=43)
        axi_write(CTRL_REG_OFF, CTRL_LOAD | CTRL_EN);

        // Necesitamos llegar a 23:59:59 y esperar 1 segundo más
        // Desde 23:43:00 faltan (59-43)*60 + 59 + 1 = 16*60+60 = 1020 segundos
        wait_seconds(1020);
        axi_read(TIME_REG_OFF, rd_data);
        expected_word = {3'b0, 5'd0, 2'b0, 6'd0, 2'b0, 6'd0, 8'b0}; // 00:00:00
        check("T7 Wrap 23:59→00:00", rd_data, expected_word);

        // ------------------------------------------------------------------
        // TEST 8: rtc_tick_1hz activo exactamente 1 ciclo
        // ------------------------------------------------------------------
        axi_write(CTRL_REG_OFF, CTRL_RST);
        axi_write(SET_REG_OFF,  32'h0000_0000);
        axi_write(CTRL_REG_OFF, CTRL_LOAD | CTRL_EN);

        // Esperar el flanco del tick
        wait(rtc_tick_1hz == 1'b1);
        @(posedge clk); // un ciclo después debe bajar
        check("T8 tick_1hz dura 1 ciclo: bajo al siguiente", {31'b0, rtc_tick_1hz}, 32'b0);

        // ------------------------------------------------------------------
        // Resumen final
        // ------------------------------------------------------------------
        $display("─────────────────────────────────────────");
        $display("RESULTADO: %0d/%0d tests pasaron", total_tests - failed_tests, total_tests);
        if (failed_tests == 0)
            $display(">>> GLOBAL PASS <<<");
        else
            $display(">>> GLOBAL FAIL — %0d errores <<<", failed_tests);
        $display("─────────────────────────────────────────");
        $finish;
    end

    // =========================================================================
    // Timeout de seguridad — evita simulación colgada
    // =========================================================================
    initial begin
        #5_000_000; // 5 ms simulados es más que suficiente con prescaler acelerado
        $error("TIMEOUT: simulación excedió el límite de tiempo");
        $finish;
    end

    // =========================================================================
    // Monitor de señales (opcional, útil para waveforms)
    // =========================================================================
    initial begin
        $dumpfile("tb_rtc_controller.vcd");
        $dumpvars(0, tb_rtc_controller);
    end

endmodule

// =============================================================================
// NOTA: Modificación requerida en rtc_controller_v1_0_S_AXI.sv
//
// Reemplazar la línea:
//   localparam integer PRESCALER_MAX = 100_000_000 - 1;
//
// Con:
//   `ifdef SIM_PRESCALER
//       localparam integer PRESCALER_MAX = `SIM_PRESCALER;
//   `else
//       localparam integer PRESCALER_MAX = 100_000_000 - 1;
//   `endif
//
// Esto no afecta la síntesis (SIM_PRESCALER no se define en Vivado synthesis
// flow) pero permite la simulación acelerada en el testbench.
// =============================================================================