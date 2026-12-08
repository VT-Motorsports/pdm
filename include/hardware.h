#pragma once

// hardware.h
#include "adc.h"
#include "can.h"
#include "gpio.h" // assumed wrapper matching the .init(port, pin, flags) API
#include "power_manager.h"
#include "vehicle_state.h"
#include <zephyr/device.h>

class Hardware
{
  public:
    Hardware(VehicleState &state);
    int init();

    /* ------------------------------------------------------------------ */
    /* ADC channels                                                        */
    /* ------------------------------------------------------------------ */
    AdcChannel i_10a_limit; /* PA4  - ADC1_INP18 */
    AdcChannel i_5a_limit;  /* PA5  - ADC1_INP19 */
    AdcChannel i_pump2;     /* PB1  - ADC1_INP5  */
    AdcChannel i_rad1_prot; /* PC1  - ADC1_INP11 */
    AdcChannel i_pump1;     /* PC4  - ADC1_INP4  */
    AdcChannel i_1a_limit1; /* PC5  - ADC1_INP8  */
    AdcChannel i_1a_limit2; /* PC0  - ADC123_INP10  */
    AdcChannel i_rad2_prot; /* PC2_C- ADC3_INP0  */

    AdcChannel i_tire_temp1; /* PA0 */
    AdcChannel i_tire_temp2; /* PA1 */
    AdcChannel i_tire_temp3; /* PA2 */
    AdcChannel i_tire_temp4; /* PA3 */
    AdcChannel i_st_wheel; /* PC3_C */

    GpioPin led_yellow; /* PE2 */
    GpioPin led_orange; /* PE3 */
    GpioPin led_red; /* PE4 */
    GpioPin led_red_orange; /* PE5 */
    GpioPin led_green; /* PE6 */

    /* ------------------------------------------------------------------ */
    /* Power gate outputs                                                  */
    /* ------------------------------------------------------------------ */
    GpioPin spare_1a_gate; /* PE12 */
    GpioPin spare_5a_gate2; /* PB14 */
    GpioPin bspd_gate; /* PE10 */
    GpioPin dash_gate; /* PE15 */
    GpioPin pump1_gate; /* PC6 */
    GpioPin rad1_gate; /* PG4 */
    GpioPin fan4_gate; /* PG5 */
    GpioPin pump2_gate; /* PG8 */
    GpioPin spare_5a_gate; /* PE11 */
    GpioPin spare_1a_gate2; /* PB15 */
    GpioPin strain_gate; /* PB10 */
    GpioPin emeter_gate; /* PB11 */
    GpioPin bms_gate; /* PB12 */
    GpioPin imd_gate; /* PE13 */
    GpioPin sd_gate; /* PE14 */
    GpioPin rad2_gate; /* PG3 */
    GpioPin fan3_gate; /* PD15 */
    GpioPin fan2_gate; /* PD14 */
    GpioPin vcu_gate; /* PG7 */
    GpioPin fan1_gate; /* PG2 */

    GpioPin st_wheel_gate; /* PB13 */
    GpioPin tire_temp1_gate; /* PD11 */
    GpioPin tire_temp2_gate; /* PD10 */
    GpioPin tire_temp3_gate; /* PD13 */
    GpioPin tire_temp4_gate; /* PD12 */

    /* ------------------------------------------------------------------ */
    /* Multiplexer select lines                                            */
    /* ------------------------------------------------------------------ */
    GpioPin mux_s1_0; /* PC14 */
    GpioPin mux_s1_1; /* PC15 */
    GpioPin mux_s2_0; /* PF0 */
    GpioPin mux_s2_1; /* PE0 */
    GpioPin mux_s3_0; /* PE1 */
    GpioPin mux_s3_1; /* PC13 */
    GpioPin mux_s4_1; /* PB7 */
    GpioPin mux_s4_0; /* PB4 */

    /* ------------------------------------------------------------------ */
    /* CAN                                                                 */
    /* ------------------------------------------------------------------ */
    CanBus can1;

    /* ------------------------------------------------------------------ */
    /* Power management                                                    */
    /* ------------------------------------------------------------------ */
    PowerManager power_mgr;

  private:
    int initializeADCs();
    int initializeGPIOs();
    int initializeCANs();
    int initializePowerManager();

    /* CAN device handle */
    const device *can1_dev_{nullptr};

    VehicleState vehicle;
};
