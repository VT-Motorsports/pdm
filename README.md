# PDM firmware

Zephyr application for the STM32H753ZIT6 SOM V1.2 and its PDM carrier. Startup
initializes GPIOs, ADCs and muxes, then enables the PROFET outputs. Diagnostics
periodically poll all PROFET current-sense inputs, report clamp-level sense
faults, and log fan2 current.
CAN initialization and heartbeat transmission are temporarily disabled while
the bus is being validated.

## Build

Activate a Zephyr workspace with the Zephyr SDK and `west`, then build from the
repository root:

```sh
west build -b vcu_stm32/stm32h753xx -d build/pdm .
```

Flash the connected board with `west flash -d build/pdm`. The custom board
definition is in `boards/st/vcu_stm32`.

## MobaXTerm current log

1. Connect the debug UART to the PC, typically through the ST-LINK virtual COM
   port. Find its COM port in Windows Device Manager.
2. In MobaXTerm, choose **Session > Serial**, select that COM port, and set
   **115200 baud, 8 data bits, no parity, 1 stop bit**, with flow control off.
3. Reset or power-cycle the board. The terminal prints `Current sense: fan2`
   periodically, and logs a channel name when its sense voltage reaches the
   fault threshold.

The console uses USART3 on PD8 (TX) and PD9 (RX). Logging is routed over UART;
a Segger RTT viewer is not needed.

## Current-sense conversion

The ADC channels use 12-bit conversion and a 3.3 V reference. For a raw ADC
sample, the nominal load current is calculated as:

```text
Vadc = raw * 3.3 V / 4096
Iload = Vadc / 1200 ohm * kILIS
```

The 1.2 kΩ sense resistor is shown in the PROFET schematics. Typical `kILIS`
defaults are 2030 for 1 A and 5 A BTG7050-1EPL channels, 6900 for 10 A
BTG7016A-1EPW channels, and 22700 for BTG7003A-1EPW pump channels. Validate
these nominal ratios on the populated hardware before treating readings as
calibrated. Fan2 is mux S4 channel 1 at PA4 / ADC1 input 18; PB4/PB7 select
the mux channel. The ADC has a 2.3 V fault threshold for the schematic's
nominal 3.0 V zener clamp, with two-scan assertion and a 2.1 V clear threshold.
The first confirmed fault on each channel is logged and triggers one 120 ms
gate-low latch reset attempt; the channel's prior enabled state is restored
afterward. The retry rearms after the fault clears. See
[the port notes](docs/som-v1.2-port.md) for all mappings and fault caveats.
