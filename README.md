# Proyecto 4 — Controlador RTC y Display sobre MicroBlazeV

---

## Estructura del repositorio

```
proyecto4/
├── doc/                        # Documentación del proyecto
│   ├── imágenes/               # Imágenes usadas en los documentos
│   ├── INFORME.md              # Informe principal del proyecto
│   └── design.md               # Documento de diseño (arquitectura, decisiones)
│
├── hw/                         # Hardware (diseño RTL y proyecto Vivado)
│   ├── constraints/
│   │   ├── cst.xdc             # Restricciones de pines y timing
│   │   └── microblaze_top_wrapper.xsa  # Export del diseño de hardware para Vitis
│   └── src/                    # Código fuente RTL
│       ├── display_controller/ # Periférico AXI: controlador del display de 7 segmentos
│       ├── rtc_controller/     # Periférico AXI: controlador de reloj en tiempo real
│       ├── xgui/               # Scripts TCL de la interfaz gráfica del IP en Vivado
│       ├── clock_system_wrapper.v  # Wrapper del sistema de clocks
│       └── component.xml       # Descriptor del IP para el catálogo de Vivado
│
├── sim/                        # Simulación y testbenches
│   ├── display_controller_tb.v     # Testbench del display controller (Verilog)
│   ├── rtc_controller_tb.sv        # Testbench del RTC controller (SystemVerilog)
│   └── prueba_perifericos.c        # Prueba de periféricos desde software (bare-metal)
│
└── sw/                         # Software embebido (C, bare-metal sobre MicroBlaze)
    ├── .rigel_lopper/          # Configuración de herramienta Lopper
    ├── .gitignore
    ├── display_driver.h        # Driver del display de 7 segmentos
    ├── rtc_driver.h            # Driver del RTC controller
    └── helloworld.c            # Aplicación principal
```

---

## Descripción de los módulos principales

### `hw/src/rtc_controller`
Periférico AXI que implementa un reloj en tiempo real con contadores de segundos, minutos y horas. Expone registros mapeados en memoria para lectura de tiempo y configuración. Incluye un flag `TICK` con semántica RW1C para sincronización con software.

### `hw/src/display_controller`
Periférico AXI que maneja el multiplexeo del display de 7 segmentos de 4 dígitos. Recibe valores BCD por registro y genera las señales de ánodo y cátodo con refresco periódico.

### `sw/helloworld.c`
Aplicación bare-metal principal. Lee el tiempo del RTC y actualiza el display en cada tick, usando los drivers definidos en `rtc_driver.h` y `display_driver.h`.

### `sim/`
Contiene los testbenches para verificación funcional de los periféricos antes de la implementación en FPGA, así como una prueba de integración en C para validar los periféricos sobre el procesador.

---

## Ramas del repositorio

| Rama               | Descripción                                              |
|--------------------|----------------------------------------------------------|
| `master`           | Rama principal, versión integrada y estable              |
| `rtc_controller`   | Desarrollo del periférico RTC                            |
| `display_controller` | Desarrollo del periférico de display                  |
| `design`           | Exploración de arquitectura y decisiones de diseño       |
| `testing`          | Pruebas de integración y simulación                      |

---

## Herramientas utilizadas

- **Vivado 2024.x** — Síntesis, implementación y generación del bitstream
- **Vitis** — Desarrollo del software embebido sobre MicroBlaze
- **SystemVerilog / Verilog** — RTL de los periféricos
- **C (bare-metal)** — Software de aplicación

---

## Autores

Desarrollado para el curso **EL3313 — Taller de Diseño Digital**, Tecnológico de Costa Rica.
