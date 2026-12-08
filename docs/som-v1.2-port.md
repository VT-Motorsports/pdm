# SOM V1.2 PDM port

Hardware sources: carrier Schematic PDF_[No Variations]-5.pdf and SOM
Schematic PDF_[No Variations]-6.pdf. The existing board target remains
`vcu_stm32/stm32h753xx` for build compatibility.

## Hardware configuration

- STM32H753ZIT6, LQFP144, 2 MB flash. Debug runner and pinctrl use the ZI package.
- 25 MHz MEMS oscillator on PH0, HSE bypass. PLL1 produces 480 MHz SYSCLK;
  PLL2 Q supplies 80 MHz FDCAN. LDO core supply uses the Zephyr default.
- CAN1 is wired to PB8 RX/PB9 TX through TJA1448 channel 1. Both standby pins are
  grounded on the SOM. CAN pins and bitrate configuration remain in the board
  and driver code, but runtime CAN initialization and heartbeat transmission
  are temporarily disabled while the bus is being validated.
- SOM LEDs: yellow PE2, orange PE3, red PE4, red-orange PE5, green PE6.
- 25 carrier high-side gates and eight mux selects are initialized from DT.
  Gates start inactive; the existing main then enables all 25 supplies.
- The existing three-byte PdmFlags layout still controls the original 20
  channels. New supplies have individual PowerManager accessors and are
  included in enable_all/disable_all.

## Current sensing

All ADCs use 12-bit conversion and a 3.3 V reference. The carrier's PC2/PC3
labels connect to PC2_C/PC3_C on the SOM MCU. ADC IDs match physical STM32
input numbers, and both initialization and pin selection come from DT.

| Signal | MCU pin | ADC/channel |
| --- | --- | --- |
| Pump 1 | PC4 | ADC1/4 |
| Pump 2 | PB1 | ADC1/5 |
| Radiator 1 | PC1 | ADC1/11 |
| Radiator 2 | PC2_C | ADC3/0 |
| 1 A mux S1 | PC5 | ADC1/8 |
| 1 A mux S2 | PC0 | ADC1/10 |
| 5 A mux S3 | PA5 | ADC1/19 |
| 10 A mux S4 | PA4 | ADC1/18 |
| Steering wheel | PC3_C | ADC3/1 |
| Tire temperature 1 | PA0 | ADC1/16 |
| Tire temperature 2 | PA1 | ADC1/17 |
| Tire temperature 3 | PA2 | ADC1/14 |
| Tire temperature 4 | PA3 | ADC1/15 |

The revised carrier has 1.2 kohm sense resistors and no old 3.3k/6.8k input
divider. Voltage scaling is now unity. ADC errors remain negative sentinels.
Acquisition uses 65 ticks, a supported STM32H7 sampling-time entry. Mux
selection waits 20 us using a busy wait. With the fitted 220 pF sense capacitor
and roughly 5.9 kohm source resistance, the RC time constant is about 1.3 us;
20 us allows over 15 time constants. Verify the selected channel has settled
on the populated board with an oscilloscope.

Nominal analog kILIS is 22700 for pump BTG7003A-1EPW and 6900 for fan/radiator
BTG7016A-1EPW, per the manufacturer datasheets:
- https://www.infineon.com/assets/row/public/documents/10/49/infineon-btg7003a-1epw-datasheet-en.pdf
- https://www.infineon.com/assets/row/public/documents/10/49/infineon-btg7016a-1epw-datasheet-en.pdf
- https://www.infineon.com/assets/row/public/documents/10/49/infineon-btg7050-1epl-datasheet-en.pdf

The 1 A and 5 A PROFET sheets specify BTG7050-1EPL, whose typical kILIS at
nominal load is 2030. The firmware uses that default for both groups.
BTG7016A-1EPW's typical ratio is 6900. The 1.2 kohm sense resistor converts
ADC voltage to IS current, then kILIS scales IS current to load current.
These typical values are estimates, not calibrated measurements. The PROFET
datasheets specify a 4.4-10 mA sense fault current (5.5 mA typical); through
the schematic's 1.2 kohm sense resistor this would exceed the ADC input range,
so the 3.0 V zener clamps the measured node. Firmware reports the first
confirmed channel fault after two consecutive samples at or above 2.3 V and
rearms after two samples at or below 2.1 V. A confirmed fault triggers one 120 ms
gate-low reset attempt for that channel. Zephyr's system workqueue restores its
prior enabled state after the delay, independently of the diagnostics thread.
The retry rearms when the fault clears. This is a clamp-level
indication, not a fault-type diagnosis. A BTG7050 5 A channel at very high
normal load can approach this voltage, so
validate the threshold against the maximum expected non-fault current.

Diagnostics polls all 25 sense paths and logs fan2 current over USART3.
There are 16 muxed paths; settling contributes 16 x 20 us = 0.32 ms per
complete scan. Based on the prior scan timing after subtracting the old 960 ms
settling delay, ADC conversions and software add roughly 10 ms. The updated
scan is therefore expected to take about 10-15 ms; with the 100 ms post-scan
delay, each channel should be sampled roughly every 110-115 ms. Confirm this
cadence on the populated board. Two-sample fault confirmation should take
roughly 220-230 ms.

## Remaining hardware limitation

Rad1_Gate_Drive and Rad2_Gate_Drive connect to low-side MOSFET gates and the
carrier's distro connector, but neither net connects to the SOM in the
supplied schematics. Firmware cannot drive these unwired nets. PWM support has
been removed from the firmware. PE11/PE13 control power supplies, and PA0/PA2
are ADC inputs. Fan/pump connectors have power connections only.

## Build and bench validation

Build from a configured Zephyr environment:

```
west build -b vcu_stm32/stm32h753xx -d build/pdm .
```

The Zephyr 4.2.0 / SDK 0.17.2 build passed, producing
`build/som-check/zephyr/zephyr.elf` and `zephyr.bin`. All 33 gate/mux
assignments and all 13 ADC nets were traced through both PDFs' connector
net lists to verify the MCU pad assignments. `git diff --check` passed.
No device has been flashed or bench tested. Verify oscillator startup, CAN bitrate,
GPIO outputs, optional capacitor population, ADC voltages and nominal
current ratios on the actual assembly.
