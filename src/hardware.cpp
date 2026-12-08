// hardware.cpp
#include "hardware.h"
#include "adc.h"
#include "vehicle_state.h"
#include "zephyr/drivers/can.h"
#include <cstdint>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <zephyr/dt-bindings/gpio/gpio.h>

LOG_MODULE_REGISTER(hardware);

/* ========================================================================== */

int Hardware::init()
{
    LOG_INF("Initializing hardware...");

    if (initializeADCs() != 0)
    {
        LOG_ERR("Failed to initialize ADCs");
        return -1;
    }

    if (initializeGPIOs() != 0)
    {
        LOG_ERR("Failed to initialize GPIOs");
        return -2;
    }

    if (initializePowerManager() != 0)
    {
        LOG_ERR("Failed to initialize power manager");
        return -3;
    }

    // CAN initialization and transmission are paused until the bus is verified.

    LOG_INF("Hardware initialized successfully");
    return 0;
}

Hardware::Hardware(VehicleState &state)
{
    this->vehicle = state;
}

/* ========================================================================== */
/* ADC                                                                         */
/* ========================================================================== */

int Hardware::initializeADCs()
{
    LOG_INF("Initializing ADCs...");

    struct Input { AdcChannel *channel; adc_dt_spec spec; const char *name; };
    const Input inputs[] = {
        {&i_pump1, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_pump1), "i_pump1"},
        {&i_pump2, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_pump2), "i_pump2"},
        {&i_rad1_prot, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_rad1_prot), "i_rad1_prot"},
        {&i_1a_limit1, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_1a_limit1), "i_1a_limit1"},
        {&i_1a_limit2, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_1a_limit2), "i_1a_limit2"},
        {&i_5a_limit, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_5a_limit), "i_5a_limit"},
        {&i_10a_limit, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_10a_limit), "i_10a_limit"},
        {&i_tire_temp1, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_tire_temp1), "i_tire_temp1"},
        {&i_tire_temp2, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_tire_temp2), "i_tire_temp2"},
        {&i_tire_temp3, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_tire_temp3), "i_tire_temp3"},
        {&i_tire_temp4, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_tire_temp4), "i_tire_temp4"},
        {&i_rad2_prot, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_rad2_prot), "i_rad2_prot"},
        {&i_st_wheel, ADC_DT_SPEC_GET_BY_NAME(DT_PATH(zephyr_user), i_st_wheel), "i_st_wheel"},
    };
    for (const auto &input : inputs)
    {
        int ret = input.channel->init(input.spec);
        if (ret != 0)
        {
            LOG_ERR("Failed to initialize %s: %d", input.name, ret);
            return ret;
        }
    }

    LOG_INF("ADCs initialized");
    return 0;
}

/* ========================================================================== */
/* GPIO                                                                        */
/* ========================================================================== */

int Hardware::initializeGPIOs()
{
    LOG_INF("Initializing GPIOs...");

    // SOM V1.2 carrier: all gates start inactive before mux setup.
    struct Output { GpioPin *pin; gpio_dt_spec spec; const char *name; };
    const Output outputs[] = {
        {&led_yellow, GPIO_DT_SPEC_GET(DT_NODELABEL(err_led_yellow), gpios), "led_yellow"},
        {&led_orange, GPIO_DT_SPEC_GET(DT_NODELABEL(err_led_orange), gpios), "led_orange"},
        {&led_red, GPIO_DT_SPEC_GET(DT_NODELABEL(err_led_red), gpios), "led_red"},
        {&led_red_orange, GPIO_DT_SPEC_GET(DT_NODELABEL(err_led_red_orange), gpios), "led_red_orange"},
        {&led_green, GPIO_DT_SPEC_GET(DT_NODELABEL(err_led_green), gpios), "led_green"},

        {&spare_1a_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(spare_1a_gate), gpios), "spare_1a_gate"},
        {&spare_5a_gate2, GPIO_DT_SPEC_GET(DT_NODELABEL(spare_5a_gate2), gpios), "spare_5a_gate2"},
        {&bspd_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(bspd_gate), gpios), "bspd_gate"},
        {&dash_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(dash_gate), gpios), "dash_gate"},
        {&pump1_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(pump1_gate), gpios), "pump1_gate"},
        {&rad1_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(rad1_gate), gpios), "rad1_gate"},
        {&fan4_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(fan4_gate), gpios), "fan4_gate"},
        {&pump2_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(pump2_gate), gpios), "pump2_gate"},
        {&spare_5a_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(spare_5a_gate), gpios), "spare_5a_gate"},
        {&spare_1a_gate2, GPIO_DT_SPEC_GET(DT_NODELABEL(spare_1a_gate2), gpios), "spare_1a_gate2"},
        {&strain_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(strain_gate), gpios), "strain_gate"},
        {&emeter_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(emeter_gate), gpios), "emeter_gate"},
        {&bms_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(bms_gate), gpios), "bms_gate"},
        {&imd_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(imd_gate), gpios), "imd_gate"},
        {&sd_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(sd_gate), gpios), "sd_gate"},
        {&rad2_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(rad2_gate), gpios), "rad2_gate"},
        {&fan3_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(fan3_gate), gpios), "fan3_gate"},
        {&fan2_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(fan2_gate), gpios), "fan2_gate"},
        {&vcu_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(vcu_gate), gpios), "vcu_gate"},
        {&fan1_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(fan1_gate), gpios), "fan1_gate"},
        {&st_wheel_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(st_wheel_gate), gpios), "st_wheel_gate"},
        {&tire_temp1_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(tire_temp1_gate), gpios), "tire_temp1_gate"},
        {&tire_temp2_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(tire_temp2_gate), gpios), "tire_temp2_gate"},
        {&tire_temp3_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(tire_temp3_gate), gpios), "tire_temp3_gate"},
        {&tire_temp4_gate, GPIO_DT_SPEC_GET(DT_NODELABEL(tire_temp4_gate), gpios), "tire_temp4_gate"},
        {&mux_s1_0, GPIO_DT_SPEC_GET(DT_NODELABEL(mux_s1_0), gpios), "mux_s1_0"},
        {&mux_s1_1, GPIO_DT_SPEC_GET(DT_NODELABEL(mux_s1_1), gpios), "mux_s1_1"},
        {&mux_s2_0, GPIO_DT_SPEC_GET(DT_NODELABEL(mux_s2_0), gpios), "mux_s2_0"},
        {&mux_s2_1, GPIO_DT_SPEC_GET(DT_NODELABEL(mux_s2_1), gpios), "mux_s2_1"},
        {&mux_s3_0, GPIO_DT_SPEC_GET(DT_NODELABEL(mux_s3_0), gpios), "mux_s3_0"},
        {&mux_s3_1, GPIO_DT_SPEC_GET(DT_NODELABEL(mux_s3_1), gpios), "mux_s3_1"},
        {&mux_s4_0, GPIO_DT_SPEC_GET(DT_NODELABEL(mux_s4_0), gpios), "mux_s4_0"},
        {&mux_s4_1, GPIO_DT_SPEC_GET(DT_NODELABEL(mux_s4_1), gpios), "mux_s4_1"},
    };

    for (const auto &output : outputs)
    {
        int ret = output.pin->init(&output.spec, GPIO_OUTPUT_INACTIVE);
        if (ret != 0)
        {
            LOG_ERR("Failed to initialize %s: %d", output.name, ret);
            return ret;
        }
    }

    LOG_INF("GPIOs initialized");
    return 0;
}

/* ========================================================================== */
/* CAN                                                                         */
/* ========================================================================== */

int Hardware::initializeCANs()
{
    LOG_INF("Initializing CANs...");

    can1_dev_ = DEVICE_DT_GET(DT_NODELABEL(fdcan1));
    if (!device_is_ready(can1_dev_))
    {
        LOG_ERR("CAN device fdcan1 not ready");
        return -1;
    }

    if (can1.init(can1_dev_, 1000000, 875) != 0)
    {
        LOG_ERR("Failed to init CAN1");
        return -10;
    }

    if (can1.set_mode(CAN_MODE_NORMAL) != 0)
        return -11;

    if (can1.start() != 0)
    {
        LOG_ERR("Failed to start CAN1");
        return -11;
    }


    LOG_INF("CANs initialized");
    return 0;
}

/* ========================================================================== */
/* PowerManager                                                                */
/* ========================================================================== */

int Hardware::initializePowerManager()
{
    LOG_INF("Initializing power manager...");

    int ret = power_mgr.init(
        /* gate pins */
        &pump1_gate, &pump2_gate, &rad1_gate, &rad2_gate, &fan1_gate, &fan2_gate, &fan3_gate, &fan4_gate, &bspd_gate,
        &dash_gate, &vcu_gate, &bms_gate, &imd_gate, &sd_gate, &emeter_gate, &strain_gate, &spare_1a_gate,
        &spare_1a_gate2, &spare_5a_gate, &spare_5a_gate2,

        /* direct ADC */
        &i_pump1, &i_pump2, &i_rad1_prot, &i_rad2_prot,

        /* MUX S1: select PC14(S0)/PC15(S1) → I_1a_Limit1 */
        &mux_s1_0, &mux_s1_1, &i_1a_limit1,

        /* MUX S2: select PF0(S0)/PE0(S1) → I_1A_Limit_2 */
        &mux_s2_0, &mux_s2_1, &i_1a_limit2,

        /* MUX S3: select PE1(S0)/PC13(S1) → I_5A_Limit */
        &mux_s3_0, &mux_s3_1, &i_5a_limit,

        /* MUX S4: select PB4(S0)/PB7(S1) → I_10A_Limit */
        &mux_s4_0, &mux_s4_1, &i_10a_limit);
    if (ret != 0)
        return ret;

    return power_mgr.init_auxiliary(&st_wheel_gate, &tire_temp1_gate, &tire_temp2_gate,
                                    &tire_temp3_gate, &tire_temp4_gate,
                                    &i_st_wheel, &i_tire_temp1, &i_tire_temp2,
                                    &i_tire_temp3, &i_tire_temp4);
}
