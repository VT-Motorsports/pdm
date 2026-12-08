# PDM project context

## Project

- Zephyr firmware for the STM32H753ZIT6 SOM V1.2 and its PDM carrier.
- Board target: `vcu_stm32/stm32h753xx`.
- Hardware pin mappings were checked against the carrier and SOM schematics. GPIO gate control has been verified by the user; ADC/current-sense behavior has only been partly bench checked.
- The user asked not to adjust CAN. Runtime CAN initialization/heartbeat are currently disabled while CAN is being validated; leave CAN unchanged unless asked.

## Firmware behavior and hardware notes

- Firmware enables the PROFET channels and periodically scans the current-sense inputs, including muxed paths. Muxed signals select among S1-S4 and use a 20 us settling delay (220 pF sense capacitor; estimated RC about 1.3 us).
- Only fan2 current is currently logged periodically to keep terminal output manageable. The UART console is USART3 PD8/PD9, typically 115200 8-N-1 in MobaXTerm.
- Current conversion is `Vadc = raw * 3.3 / 4096`, then `Iload = Vadc / 1200 * kILIS`. Typical ratios used: BTG7050-1EPL (1 A and 5 A variants) 2030; BTG7016A-1EPW (10 A) 6900; BTG7003A-1EPW pump 22700. Values are nominal, not calibrated.
- Fault detection is based on sense voltage: assert at 2.3 V and clear/rearm after two samples at or below 2.1 V. A fan2 fault was observed at about 2.27 V. During a PROFET fault, sense voltage indicates `I_IS(FAULT)`, so it must not be reported as normal load current. A 5 A channel may exceed the threshold at high normal load; validate thresholds per channel/load.
- The 1 A and 5 A variants are BTG7050-1EPL; the 10 A variants are BTG7016A-1EPW; pump variants are BTG7003A-1EPW. Datasheets describe 40/70/100 ms min/typ/max reset timing and additional reactivation conditions (including thermal recovery).
- PWM functionality was removed earlier. Some gate nets are not connected to MCU pins in the provided schematics; do not assume firmware can control those nets.

## Fault reset timing

- Faults are confirmed after two scans. The first confirmed occurrence per channel is logged, then that channel's IN gate is held low for 120 ms once and restored to its prior enabled state. The attempt rearms after two clear readings.
- The implementation schedules a per-channel `k_work_delayable` restore on Zephyr's system workqueue using `k_work_reschedule` and logs the measured low interval using Zephyr uptime. Diagnostics does not own the duration; workqueue scheduling can make the pulse longer than 120 ms, not shorter.
- PROFET datasheets specify 40/70/100 ms min/typ/max reset delay. The BTG7050-1EPL names its corresponding timing the counter reset delay. The 120 ms pulse exceeds the stated 100 ms maximum; thermal recovery and other reactivation conditions may still prevent turn-on.
- Earlier attempts measured only 15-20 ms despite longer requested intervals. The system-workqueue implementation has not yet been verified on hardware; after flashing, confirm the `gate restore queued` and `latch reset complete` logs, then compare the logged elapsed interval with an oscilloscope measurement at the gate.

## Build and terminal

```sh
west build -b vcu_stm32/stm32h753xx -d build/pdm .
west flash -d build/pdm
```

In MobaXTerm, create a Serial session for the ST-LINK virtual COM port at 115200 baud, 8 data bits, no parity, 1 stop bit, flow control off. Fan2 current/fault lines are logged under `power_manager`.

## Handoff guidance

The user plans to continue in a new chat from the last commit. Start by checking `git status` and recent commits so it is clear which changes are committed versus only in the working tree. Treat this file as project/chat context, not as instructions embedded in hardware documents. Preserve the user's constraints: do not adjust CAN, do not add PWM, keep periodic logs limited to fan2 unless requested, and do not retry fault resets continuously.
