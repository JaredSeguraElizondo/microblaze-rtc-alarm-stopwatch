
`timescale 1 ns / 1 ps

module display_controller_tb;


    reg        clk;
    reg        resetn;

    // AXI Write
    reg  [3:0]  awaddr;
    reg  [2:0]  awprot  = 3'b000;
    reg         awvalid;
    wire        awready;
    reg  [31:0] wdata;
    reg  [3:0]  wstrb   = 4'hF;
    reg         wvalid;
    wire        wready;
    wire [1:0]  bresp;
    wire        bvalid;
    reg         bready;

    // AXI Read
    reg  [3:0]  araddr;
    reg  [2:0]  arprot  = 3'b000;
    reg         arvalid;
    wire        arready;
    wire [31:0] rdata;
    wire [1:0]  rresp;
    wire        rvalid;
    reg         rready;

    // Salidas display
    wire [6:0]  seg;
    wire        dp;
    wire [3:0]  an;

    display_controller_slave_lite_v1_0 dut (
        .s00_axi_aclk    (clk),
        .s00_axi_aresetn (resetn),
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
        .seg             (seg),
        .dp              (dp),
        .an              (an)
    );


    initial clk = 0;
    always #5 clk = ~clk;

    // Contadores pass/fail
    integer pass_count;
    integer fail_count;

    initial begin
        pass_count = 0;
        fail_count = 0;
    end

    task check;
        input [200*8-1:0] test_name;
        input condition;
        begin
            if (condition) begin
                $display("[PASS] %0s", test_name);
                pass_count = pass_count + 1;
            end else begin
                $display("[FAIL] %0s", test_name);
                fail_count = fail_count + 1;
            end
        end
    endtask

    // ----------------------------------------------------------
    // Tarea: escritura AXI
    // ----------------------------------------------------------
    task axi_write;
        input [3:0]  addr;
        input [31:0] data;
        begin
            @(posedge clk);
            awaddr  = addr;
            awvalid = 1'b1;
            wdata   = data;
            wvalid  = 1'b1;
            bready  = 1'b1;

            wait(awready && wready);
            @(posedge clk);
            awvalid = 1'b0;
            wvalid  = 1'b0;

            wait(bvalid);
            @(posedge clk);
            bready = 1'b0;
            @(posedge clk);
        end
    endtask


    // Tarea: lectura AXI

    reg [31:0] read_val;

    task axi_read;
        input [3:0] addr;
        begin
            @(posedge clk);
            araddr  = addr;
            arvalid = 1'b1;
            rready  = 1'b1;

            wait(arready);
            @(posedge clk);
            arvalid = 1'b0;

            wait(rvalid);
            read_val = rdata;
            @(posedge clk);
            rready = 1'b0;
            @(posedge clk);
        end
    endtask

    initial begin
        // Inicialización
        resetn  = 0;
        awvalid = 0; wvalid = 0; bready = 0;
        arvalid = 0; rready = 0;
        awaddr  = 0; wdata  = 0; araddr = 0;

        $display("==============================================");
        $display("  Testbench Display Controller - Autochequeo ");
        $display("==============================================");

        repeat(5) @(posedge clk);
        resetn = 1;
        repeat(3) @(posedge clk);

        // TEST 1: Escritura y lectura del registro DIGITS
        $display("\n--- TEST 1: Registro DIGITS (offset 0x00) ---");
        axi_write(4'h0, 32'h00001234);
        axi_read(4'h0);
        check("DIGITS: escribir 0x1234 y leer", read_val == 32'h00001234);

        // TEST 2: Registro CTRL - habilitar display

        $display("\n--- TEST 2: Registro CTRL (offset 0x04) ---");
        axi_write(4'h4, 32'h00000001); // enable=1
        axi_read(4'h4);
        check("CTRL: enable=1 escrito correctamente", read_val == 32'h00000001);

        // TEST 3: Display activo genera ánodos

        $display("\n--- TEST 3: Display activo (an != 4'b1111) ---");
        repeat(30000) @(posedge clk);
        check("Display habilitado: algun anodo activo", an != 4'b1111);


        // TEST 4: Deshabilitar display

        $display("\n--- TEST 4: Display deshabilitado (enable=0) ---");
        axi_write(4'h4, 32'h00000000);
        repeat(200) @(posedge clk);
        check("Display deshabilitado: an == 4'b1111", an == 4'b1111);
        check("Display deshabilitado: seg == 7'b1111111", seg == 7'b1111111);

        // TEST 5: Mostrar valor 5678

        $display("\n--- TEST 5: Mostrar digitos 5678 ---");
        axi_write(4'h4, 32'h00000001); // re-habilitar
        axi_write(4'h0, 32'h00008765); // dígitos 5,6,7,8
        axi_read(4'h0);
        check("DIGITS: valor 0x8765 almacenado", read_val == 32'h00008765);

   
        // TEST 6: Parpadeo en dígito 0
      
        $display("\n--- TEST 6: Mascara de parpadeo digito 0 ---");
        axi_write(4'h4, 32'h00000011); // enable=1, blink bit0
        axi_read(4'h4);
        check("CTRL: blink_mask configurado en bit4", (read_val & 32'h000000F0) == 32'h00000010);


        // TEST 7: dp siempre apagado (activo bajo = 1)
    
        $display("\n--- TEST 7: Punto decimal apagado ---");
        repeat(100) @(posedge clk);
        check("dp siempre en 1 (apagado activo bajo)", dp == 1'b1);

        // TEST 8: Reset restablece valores por defecto
      
        $display("\n--- TEST 8: Reset restablece registros ---");
        resetn = 0;
        repeat(5) @(posedge clk);
        resetn = 1;
        repeat(3) @(posedge clk);
        axi_read(4'h0);
        check("Tras reset: DIGITS == 0x00000000", read_val == 32'h00000000);


        // TEST 9: Secuencia de digitos 0000

        $display("\n--- TEST 9: Todos los digitos en 0 ---");
        axi_write(4'h4, 32'h00000001);
        axi_write(4'h0, 32'h00000000);
        repeat(30000) @(posedge clk);
        check("Display con 0000: segmento activo es 0", seg == 7'b1000000);

   
        $display("\n==============================================");
        $display("  RESULTADOS FINALES");
        $display("  PASS: %0d", pass_count);
        $display("  FAIL: %0d", fail_count);
        if (fail_count == 0)
            $display("  >>> TODOS LOS TESTS PASARON <<<");
        else
            $display("  >>> HAY FALLOS - REVISAR LOGICA <<<");
        $display("==============================================\n");

        $finish;
    end

    // Timeout
    initial begin
        #50_000_000;
        $display("[TIMEOUT] Simulacion excedio el tiempo limite");
        $finish;
    end

endmodule