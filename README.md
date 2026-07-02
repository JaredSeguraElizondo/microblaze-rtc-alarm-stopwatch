# Embedded Digital Clock on MicroBlaze V — RTC, Alarm & Stopwatch

## Overview

A complete embedded system built around AMD's **MicroBlaze V** (32-bit RISC-V soft-core) on a Basys3 (Artix-7) FPGA, implementing a digital clock with three operating modes: real-time clock (HH:MM), a programmable alarm, and a stopwatch with hundredths-of-a-second resolution.

The design follows a **hardware/software split by design intent**: tasks that need strict timing precision or continuous activity — real-time counting and display refresh — run as custom AXI4-Lite peripherals in SystemVerilog, fully decoupled from CPU load. Coordination logic, the mode state machine, alarm comparison, and the stopwatch run in a bare-metal C polling loop on the MicroBlaze V. This keeps the time base free of jitter from UI/display work, while keeping the software side simple and fully deterministic.

**Full technical reports (Spanish):** [`doc/design.md`](./doc/design.md) (4-level architecture, block diagrams, design rationale) and [`doc/INFORME.md`](./doc/INFORME.md) (background research, formal interface specs, verification results, hardware findings).

---

## System Specs

| | |
|---|---|
| Platform | Basys3, Artix-7 `xc7a35tcpg236-1` |
| Processor | MicroBlaze V (32-bit RISC-V soft-core, RV32I) |
| Tools | Vivado 2025.2 · Vitis 2025.2 |
| Clocking | Single 100 MHz domain (no CDC anywhere in the design) |
| Program memory | 32 KB Block RAM (local, deterministic latency) |
| Interrupts | AXI INTC instantiated but unused — firmware runs by polling (see *Design Decisions*) |

**Modes:** clock (HH:MM, 1 Hz seconds LED), alarm (configurable HH:MM, auto-trigger + buzzer + auto-cancel), stopwatch (SS.CC, start/stop/reset, caps at 99.99). Four buttons are multiplexed across modes for navigation/configuration.

---

## Custom AXI4-Lite Peripherals

Two custom peripherals were designed, verified, and packaged as Vivado IP:

### RTC Controller (`rtc_controller_v1_0`)

Maintains HH:MM:SS autonomously in hardware and generates a precise 1 Hz tick. Exposes both an AXI4-Lite slave interface and direct hardware outputs (`rtc_hours`, `rtc_minutes`, `rtc_seconds`, `rtc_tick_1hz`) for other modules to consume without going through the bus.

| Offset | Register | Access | Fields | Semantics |
|---|---|---|---|---|
| `0x00` | `TIME_REG` | R | `[28:24]`=HH, `[21:16]`=MM, `[13:8]`=SS | Current time; writes ignored |
| `0x04` | `SET_REG` | W/R-echo | `[28:24]`=HH, `[21:16]`=MM | Value loaded on `LOAD` |
| `0x08` | `CTRL_REG` | W/R-echo | `[2]`=LOAD, `[1]`=EN, `[0]`=RST | LOAD self-clears next cycle; EN freezes counters (level); RST holds all counters at 0 |
| `0x0C` | `STATUS_REG` | R | `[0]`=TICK_1HZ | High for exactly 1 cycle per second |

Range-checked on load (HH > 23 → 0, MM > 59 → 0, SS always resets to 0).

### Display Controller (`display_controller_slave_lite_v1_0`)

Multiplexes the 4-digit 7-segment display autonomously — BCD-in, segment-driven-out, no CPU involvement once configured.

| Offset | Register | Access | Fields | Semantics |
|---|---|---|---|---|
| `0x00` | `DIGITS` | W/R-echo | `[3:0]`=D0 … `[15:12]`=D3 | Four BCD nibbles (D0 = rightmost digit) |
| `0x04` | `CTRL` | W/R-echo | `[0]`=enable, `[7:4]`=blink_mask | `enable=0` blanks all anodes; each `blink_mask` bit toggles its digit at ~2 Hz |

---

## Verification

Both custom peripherals were verified with self-checking SystemVerilog testbenches using reusable AXI `axi_write`/`axi_read` transaction tasks with full handshake (`VALID`/`READY` on every channel).

| Peripheral | Tests | Result |
|---|---|---|
| RTC Controller | reset, time load, tick advance, SS→MM and HH:MM:SS wrap, range clamping, freeze on `EN=0`, LOAD auto-clear, 1-cycle tick pulse width | **11/11 PASS** |
| Display Controller | register read/write, display-active/disabled states, digit storage, blink-mask config, decimal point, reset behavior, BCD→segment decode | **10/10 PASS** |

The RTC testbench uses an accelerated prescaler (100 cycles/tick instead of 100,000,000) to compress minutes of simulated clock operation into microseconds — restored to the production value before synthesis.

---

## System Integration (4th-level block diagram)

| Block | Role |
|---|---|
| `MicroBlaze V` | Runs the firmware; AXI master |
| `Local Memory` (32 KB BRAM) | Program + data, via ILMB/DLMB |
| `Clocking Wizard` | Conditions the single-ended 100 MHz board oscillator |
| `Processor System Reset` | Synchronized resets, gated by `locked` |
| `AXI Interconnect` | Routes the CPU's AXI master to all slaves |
| `RTC Controller` *(custom)* | HH:MM:SS + 1 Hz tick |
| `Display Controller` *(custom)* | 4-digit multiplexed 7-seg output |
| `AXI GPIO` | Buttons (in) / status LEDs (out) |
| `AXI Timer` | PWM buzzer tone (two-counter mode, `GenerateOut0 XOR GenerateOut1`) |
| `AXI UARTLite` | Debug console over USB-UART (dev only, not in the clock's critical path) |
| `AXI INTC` + Concat | Present as MicroBlaze V infrastructure; unused (firmware polls) |
| `MDM` | JTAG debug |

---

## Hardware Results

- **Clock mode:** HH:MM updates every second; seconds LED blinks at 1 Hz; time configuration gives visual blink feedback on the active field.
- **Stopwatch mode:** SS.CC display, working start/stop/reset, caps (does not overflow) at 99.99.
- **Alarm mode:** auto-triggers exactly when RTC time matches the configured alarm at `SS=0`; buzzer sounds a 5 kHz tone for 60 s or until any button is pressed; LEDs blink in sync during the alert.
- **Simultaneous operation:** the RTC keeps accurate time while the stopwatch or alarm are active, confirming the hardware time base is fully decoupled from CPU load.

---

## Design Decisions

- **Single 100 MHz clock domain** — eliminates clock-domain-crossing logic entirely; timing closure has ample margin on the Basys3's Artix-7.
- **RTC + display in hardware, alarm + stopwatch in software** — the two continuous, timing-critical tasks got dedicated hardware; alarm comparison and the stopwatch tick run in the polling loop, since second/hundredth-of-a-second resolution is well within what a software loop can hold, and this avoided adding two more custom peripherals.
- **Polling instead of interrupts** — simpler, fully linear/predictable control flow. Since user interaction happens on a ~10s-of-ms scale and the loop completes each iteration in microseconds, response latency is a non-issue. The AXI Interrupt Controller is present as MicroBlaze V infrastructure but unused.
- **Local BRAM only** — firmware fits under 32 KB, so no external memory controller is needed; gives fixed, deterministic access latency.

### Known limitations
- **Stopwatch precision:** hundredths are timed in software with a calibrated delay loop; per-iteration work (display writes, button reads) introduces a small cumulative drift. A hardware hundredths counter would be needed for lab/sports-grade precision.
- **No persistence across resets:** the RTC has no non-volatile storage; it always boots to the firmware's initial time (12:00). A future improvement could sync time over UART from a host PC.
- **Interrupt Controller unused:** instantiated but no ISRs are registered; migrating to interrupts would cut response latency and free CPU cycles during idle waits.

### Notable debugging finding
The buzzer initially produced no output despite correct-looking Timer register values. Root cause: the **GENT bit** (bit 2 of TCSR0/TCSR1) — which routes `GenerateOut` to the physical pin — was omitted; without it the counter runs internally but never reaches the output. Fixed by writing `0x00000236`/`0x00000296` to explicitly assert GENT alongside the enable bits.

---

## Repository Structure

```
├── doc/                          # Design + technical reports (Spanish), images
├── hw/
│   ├── constraints/               # Pin/timing constraints, exported .xsa for Vitis
│   └── src/
│       ├── rtc_controller/        # Custom AXI4-Lite peripheral
│       ├── display_controller/    # Custom AXI4-Lite peripheral
│       └── clock_system_wrapper.v
├── sim/                           # Self-checking testbenches + C peripheral test
└── sw/                            # Bare-metal C firmware (drivers + application)
```

**Branches:** `master` (integrated/stable) · `rtc_controller` · `display_controller` · `design` · `testing`.

---

## Tools

Vivado 2025.2 (synthesis, implementation, block design) · Vitis 2025.2 (embedded software, debug) · SystemVerilog (custom peripherals) · C (bare-metal application).

---

## Authors

Developed for **EL3313 — Digital Design Workshop**, Instituto Tecnológico de Costa Rica (TEC), I Semester 2026.
