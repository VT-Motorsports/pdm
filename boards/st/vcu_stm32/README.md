# PDM on STM32H753ZIT6 SOM V1.2

The board target is `vcu_stm32/stm32h753xx`. The MCU is STM32H753ZIT6
(LQFP144), with a 25 MHz HSE bypass oscillator, onboard CAN transceiver,
SWD/debug UART and status LEDs.

See [the port notes](../../../docs/som-v1.2-port.md) for the revised carrier
wiring, ADC channel table, CAN configuration and current-sense details.

```
west build -b vcu_stm32/stm32h753xx -d build/pdm .
west flash -d build/pdm
```

The existing startup enables every high-side supply after initialization.
The UART console is USART3 (PD8 TX / PD9 RX) at 115200 baud. Open a MobaXTerm
Serial session on the debug COM port to view the periodic fan1 current log.
