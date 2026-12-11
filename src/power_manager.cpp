// power_manager.cpp
#include "power_manager.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(power_manager);

/* ========================================================================== */
/* Nominal analog sense ratios from the PROFET variants in the schematics.
 * 1A/5A use BTG7050-1EPL; pump channels use BTG7003A-1EPW; fan/radiator
 * channels use BTG7016A-1EPW. These typical ratios are not calibration data.
 */
static constexpr float K_ILIS_PUMP = 22700.0f; // BTG7003A-1EPW
static constexpr float K_ILIS_RAD = 6900.0f;   // BTG7016A-1EPW
static constexpr float K_ILIS_10A = 6900.0f;  // BTG7016A-1EPW
static constexpr float K_ILIS_5A = 2030.0f;   // BTG7050-1EPL
static constexpr float K_ILIS_1A = 2030.0f;   // BTG7050-1EPL

/* The schematics use a nominal 3.0 V zener on the ADC sense node. Use a
 * lower assertion level to allow for its knee/tolerance; require two scans
 * to reject isolated noise. Clear only after two readings below hysteresis.
 */
static constexpr float SENSE_FAULT_ASSERT_V = 2.30f;
static constexpr float SENSE_FAULT_CLEAR_V = 2.10f;
static constexpr uint8_t SENSE_FAULT_CONFIRM_SCANS = 2U;
static constexpr int64_t PROFET_LATCH_RESET_LOW_MS = 120;

/* ========================================================================== */
/* init()                                                                      */
/* ========================================================================== */

int PowerManager::init(GpioPin *gate_pump1, GpioPin *gate_pump2, GpioPin *gate_rad1, GpioPin *gate_rad2,
                       GpioPin *gate_fan1, GpioPin *gate_fan2, GpioPin *gate_fan3, GpioPin *gate_fan4,
                       GpioPin *gate_bspd, GpioPin *gate_dash, GpioPin *gate_vcu, GpioPin *gate_bms, GpioPin *gate_imd,
                       GpioPin *gate_sd, GpioPin *gate_emeter, GpioPin *gate_strain, GpioPin *gate_spare_1a,
                       GpioPin *gate_spare_1a_2, GpioPin *gate_spare_5a, GpioPin *gate_spare_5a_2,
                       AdcChannel *adc_pump1, AdcChannel *adc_pump2, AdcChannel *adc_rad1, AdcChannel *adc_rad2,
                       GpioPin *s1_s0, GpioPin *s1_s1, AdcChannel *adc_s1_out, GpioPin *s2_s0, GpioPin *s2_s1,
                       AdcChannel *adc_s2_out, GpioPin *s3_s0, GpioPin *s3_s1, AdcChannel *adc_s3_out, GpioPin *s4_s0,
                       GpioPin *s4_s1, AdcChannel *adc_s4_out)
{
    LOG_INF("Initializing power manager...");

    /* Apply kILIS defaults for any group not manually overridden */
    if (k_pump1_ == 0.0f)
        k_pump1_ = K_ILIS_PUMP;
    if (k_pump2_ == 0.0f)
        k_pump2_ = K_ILIS_PUMP;
    if (k_rad1_ == 0.0f)
        k_rad1_ = K_ILIS_RAD;
    if (k_rad2_ == 0.0f)
        k_rad2_ = K_ILIS_RAD;
    if (k_fans_ == 0.0f)
        k_fans_ = K_ILIS_10A;
    if (k_5a_ == 0.0f)
        k_5a_ = K_ILIS_5A;
    if (k_1a_ == 0.0f)
        k_1a_ = K_ILIS_1A;

    int ret = 0;

    /* ------------------------------------------------------------------ */
    /* Build multiplexers                                                   */
    /* ------------------------------------------------------------------ */
    if ((ret = mux_s1_.init(s1_s0, s1_s1, adc_s1_out, "S1")) != 0)
        return ret;
    if ((ret = mux_s2_.init(s2_s0, s2_s1, adc_s2_out, "S2")) != 0)
        return ret;
    if ((ret = mux_s3_.init(s3_s0, s3_s1, adc_s3_out, "S3")) != 0)
        return ret;
    if ((ret = mux_s4_.init(s4_s0, s4_s1, adc_s4_out, "S4")) != 0)
        return ret;

    /* ------------------------------------------------------------------ */
    /* Direct-sense channels (pump / rad — own dedicated ADC lines)        */
    /* ------------------------------------------------------------------ */
    pump1_ = Profet{"pump1", k_pump1_};
    pump2_ = Profet{"pump2", k_pump2_};
    rad1_ = Profet{"rad1", k_rad1_};
    rad2_ = Profet{"rad2", k_rad2_};

    if ((ret = pump1_.init(gate_pump1, adc_pump1)) != 0)
    {
        LOG_ERR("pump1 init");
        return ret;
    }
    if ((ret = pump2_.init(gate_pump2, adc_pump2)) != 0)
    {
        LOG_ERR("pump2 init");
        return ret;
    }
    if ((ret = rad1_.init(gate_rad1, adc_rad1)) != 0)
    {
        LOG_ERR("rad1 init");
        return ret;
    }
    if ((ret = rad2_.init(gate_rad2, adc_rad2)) != 0)
    {
        LOG_ERR("rad2 init");
        return ret;
    }

    /* ------------------------------------------------------------------ */
    /* MUX S1 — I_1a_Limit1 (PC5/INP8)                                    */
    /*   ch0=imd  ch1=bspd  ch2=bms  ch3=spare_1a                         */
    /* ------------------------------------------------------------------ */
    imd_ = Profet{"imd", k_1a_};
    bspd_ = Profet{"bspd", k_1a_};
    bms_ = Profet{"bms", k_1a_};
    spare_1a_ = Profet{"spare_1a", k_1a_};

    if ((ret = imd_.init(gate_imd, &mux_s1_, 0)) != 0)
    {
        LOG_ERR("imd init");
        return ret;
    }
    if ((ret = bspd_.init(gate_bspd, &mux_s1_, 1)) != 0)
    {
        LOG_ERR("bspd init");
        return ret;
    }
    if ((ret = bms_.init(gate_bms, &mux_s1_, 2)) != 0)
    {
        LOG_ERR("bms init");
        return ret;
    }
    if ((ret = spare_1a_.init(gate_spare_1a, &mux_s1_, 3)) != 0)
    {
        LOG_ERR("spare_1a init");
        return ret;
    }

    /* ------------------------------------------------------------------ */
    /* MUX S2 — I_1A_Limit_2 (**see note in header**)                     */
    /*   ch0=vcu  ch1=emeter  ch2=spare_1a_2  ch3=strain                  */
    /* ------------------------------------------------------------------ */
    vcu_ = Profet{"vcu", k_1a_};
    emeter_ = Profet{"emeter", k_1a_};
    spare_1a_2_ = Profet{"spare_1a_2", k_1a_};
    strain_ = Profet{"strain", k_1a_};

    if ((ret = vcu_.init(gate_vcu, &mux_s2_, 0)) != 0)
    {
        LOG_ERR("vcu init");
        return ret;
    }
    if ((ret = emeter_.init(gate_emeter, &mux_s2_, 1)) != 0)
    {
        LOG_ERR("emeter init");
        return ret;
    }
    if ((ret = spare_1a_2_.init(gate_spare_1a_2, &mux_s2_, 2)) != 0)
    {
        LOG_ERR("spare_1a_2 init");
        return ret;
    }
    if ((ret = strain_.init(gate_strain, &mux_s2_, 3)) != 0)
    {
        LOG_ERR("strain init");
        return ret;
    }

    /* ------------------------------------------------------------------ */
    /* MUX S3 — I_5A_Limit (PA5/INP19)                                    */
    /*   ch0=dash  ch1=spare_5a  ch2=spare_5a_2  ch3=sd                   */
    /* ------------------------------------------------------------------ */
    dash_ = Profet{"dash", k_5a_};
    spare_5a_ = Profet{"spare_5a", k_5a_};
    spare_5a_2_ = Profet{"spare_5a_2", k_5a_};
    sd_ = Profet{"sd", k_5a_};

    if ((ret = dash_.init(gate_dash, &mux_s3_, 0)) != 0)
    {
        LOG_ERR("dash init");
        return ret;
    }
    if ((ret = spare_5a_.init(gate_spare_5a, &mux_s3_, 1)) != 0)
    {
        LOG_ERR("spare_5a init");
        return ret;
    }
    if ((ret = spare_5a_2_.init(gate_spare_5a_2, &mux_s3_, 2)) != 0)
    {
        LOG_ERR("spare_5a_2 init");
        return ret;
    }
    if ((ret = sd_.init(gate_sd, &mux_s3_, 3)) != 0)
    {
        LOG_ERR("sd init");
        return ret;
    }

    /* ------------------------------------------------------------------ */
    /* MUX S4 — I_10A_Limit (PA4/INP18)                                   */
    /*   ch0=fan1  ch1=fan2  ch2=fan3  ch3=fan4                           */
    /* ------------------------------------------------------------------ */
    fan1_ = Profet{"fan1", k_fans_};
    fan2_ = Profet{"fan2", k_fans_};
    fan3_ = Profet{"fan3", k_fans_};
    fan4_ = Profet{"fan4", k_fans_};

    if ((ret = fan1_.init(gate_fan1, &mux_s4_, 0)) != 0)
    {
        LOG_ERR("fan1 init");
        return ret;
    }
    if ((ret = fan2_.init(gate_fan2, &mux_s4_, 1)) != 0)
    {
        LOG_ERR("fan2 init");
        return ret;
    }
    if ((ret = fan3_.init(gate_fan3, &mux_s4_, 2)) != 0)
    {
        LOG_ERR("fan3 init");
        return ret;
    }
    if ((ret = fan4_.init(gate_fan4, &mux_s4_, 3)) != 0)
    {
        LOG_ERR("fan4 init");
        return ret;
    }

    initialized_ = true;
    for (SenseFaultState &state : sense_fault_states_)
        k_work_init_delayable(&state.reset_work, latch_reset_work_handler);
    LOG_INF("Power manager initialized — all 20 channels ready");
    return 0;
}

/* ========================================================================== */
/* apply_flags()                                                               */
/* ========================================================================== */

int PowerManager::init_auxiliary(GpioPin *st_wheel, GpioPin *tire1, GpioPin *tire2,
                                 GpioPin *tire3, GpioPin *tire4,
                                 AdcChannel *wheel_adc, AdcChannel *tire1_adc, AdcChannel *tire2_adc,
                                 AdcChannel *tire3_adc, AdcChannel *tire4_adc)
{
    if (!initialized_)
        return -1;

    GpioPin *gates[] = {st_wheel, tire1, tire2, tire3, tire4};
    AdcChannel *adcs[] = {wheel_adc, tire1_adc, tire2_adc, tire3_adc, tire4_adc};
    Profet *channels[] = {&st_wheel_, &tire_temp1_, &tire_temp2_, &tire_temp3_, &tire_temp4_};
    for (int i = 0; i < 5; ++i)
    {
        if (!gates[i] || !gates[i]->is_initialized())
            return -1;
        *channels[i] = Profet{channels[i]->name(), k_1a_};
        int ret = channels[i]->init(gates[i], adcs[i]);
        if (ret != 0)
            return ret;
    }
    auxiliary_initialized_ = true;
    return 0;
}

int PowerManager::apply_flags(const PdmFlags &flags)
{
    if (!initialized_)
    {
        LOG_ERR("PowerManager not initialized");
        return -1;
    }

    int ret = 0;
    ret |= apply_one(pump1_, flags.pump1);
    ret |= apply_one(pump2_, flags.pump2);
    ret |= apply_one(rad1_, flags.rad1);
    ret |= apply_one(rad2_, flags.rad2);
    ret |= apply_one(fan1_, flags.fan1);
    ret |= apply_one(fan2_, flags.fan2);
    ret |= apply_one(fan3_, flags.fan3);
    ret |= apply_one(fan4_, flags.fan4);
    ret |= apply_one(bspd_, flags.bspd);
    ret |= apply_one(dash_, flags.dash);
    ret |= apply_one(vcu_, flags.vcu);
    ret |= apply_one(bms_, flags.bms);
    ret |= apply_one(imd_, flags.imd);
    ret |= apply_one(sd_, flags.sd);
    ret |= apply_one(emeter_, flags.emeter);
    ret |= apply_one(strain_, flags.strain);
    ret |= apply_one(spare_1a_, flags.spare_1a);
    ret |= apply_one(spare_1a_2_, flags.spare_1a_2);
    ret |= apply_one(spare_5a_, flags.spare_5a);
    ret |= apply_one(spare_5a_2_, flags.spare_5a_2);
    return ret;
}
/* ========================================================================== */
/* enable_all()                                                                */
/* ========================================================================== */

int PowerManager::enable_all()
{
    LOG_INF("Enabling all PROFET channels");

    /* These startup loads use BTG7003A (pumps) and BTG7016A (radiators/fans).
     * Start each with the datasheet CLS pulse train before the normal ON state.
     */
    int ret = 0;
    ret |= pump1_.enable_cls();
    ret |= pump2_.enable_cls();
    ret |= rad1_.enable_cls();
    ret |= rad2_.enable_cls();
    ret |= fan1_.enable_cls();
    ret |= fan2_.enable_cls();
    ret |= fan3_.enable_cls();
    ret |= fan4_.enable_cls();
    if (ret != 0)
    {
        /* Do not fall back to an immediate normal turn-on after a failed CLS
         * waveform. Keep the affected startup group de-energized instead.
         */
        pump1_.disable();
        pump2_.disable();
        rad1_.disable();
        rad2_.disable();
        fan1_.disable();
        fan2_.disable();
        fan3_.disable();
        fan4_.disable();
        LOG_ERR("CLS startup failed; pumps, radiators, and fans left off");
        return ret;
    }

    PdmFlags flags{};
    flags.pump1 = 1;
    flags.pump2 = 1;
    flags.rad1 = 1;
    flags.rad2 = 1;
    flags.fan1 = 1;
    flags.fan2 = 1;
    flags.fan3 = 1;
    flags.fan4 = 1;
    flags.bspd = 1;
    flags.dash = 1;
    flags.vcu = 1;
    flags.bms = 1;
    flags.imd = 1;
    flags.sd = 1;
    flags.emeter = 1;
    flags.strain = 1;
    flags.spare_1a = 1;
    flags.spare_1a_2 = 1;
    flags.spare_5a = 1;
    flags.spare_5a_2 = 1;

    ret |= apply_flags(flags);
    if (auxiliary_initialized_)
    {
        ret |= st_wheel_.enable();
        ret |= tire_temp1_.enable();
        ret |= tire_temp2_.enable();
        ret |= tire_temp3_.enable();
        ret |= tire_temp4_.enable();
    }
    return ret;
}

/* ========================================================================== */
/* disable_all()                                                               */
/* ========================================================================== */

int PowerManager::disable_all()
{
    LOG_WRN("Disabling all PROFET channels");
    int ret = 0;
    ret |= pump1_.disable();
    ret |= pump2_.disable();
    ret |= rad1_.disable();
    ret |= rad2_.disable();
    ret |= fan1_.disable();
    ret |= fan2_.disable();
    ret |= fan3_.disable();
    ret |= fan4_.disable();
    ret |= bspd_.disable();
    ret |= dash_.disable();
    ret |= vcu_.disable();
    ret |= bms_.disable();
    ret |= imd_.disable();
    ret |= sd_.disable();
    ret |= emeter_.disable();
    ret |= strain_.disable();
    ret |= spare_1a_.disable();
    ret |= spare_1a_2_.disable();
    ret |= spare_5a_.disable();
    ret |= spare_5a_2_.disable();
    if (auxiliary_initialized_)
    {
        ret |= st_wheel_.disable();
        ret |= tire_temp1_.disable();
        ret |= tire_temp2_.disable();
        ret |= tire_temp3_.disable();
        ret |= tire_temp4_.disable();
    }
    return ret;
}

/* ========================================================================== */
/* log_currents()                                                              */
/* ========================================================================== */

void PowerManager::log_currents()
{
    /* Read every PROFET sense path once per scan. Muxed channels are sampled
     * serially with their configured settling delay. */
    Profet *channels[] = {&pump1_, &pump2_, &rad1_, &rad2_,
                          &imd_, &bspd_, &bms_, &spare_1a_,
                          &vcu_, &emeter_, &spare_1a_2_, &strain_,
                          &dash_, &spare_5a_, &spare_5a_2_, &sd_,
                          &fan1_, &fan2_, &fan3_, &fan4_};
    ProfetCurrentReading fan2_reading{-1, -1.0f, -1.0f};
    size_t channel_index = 0;
    for (Profet *channel : channels)
    {
        const ProfetCurrentReading reading = channel->read_current_sample();
        update_sense_fault(channel_index++, *channel, reading);
        if (channel == &fan2_)
        {
            fan2_reading = reading;
            if (sense_fault_states_[channel_index - 1].active)
                fan2_reading.current_amps = -1.0f;
        }
    }

    if (auxiliary_initialized_)
    {
        Profet *auxiliary_channels[] = {&st_wheel_, &tire_temp1_, &tire_temp2_, &tire_temp3_, &tire_temp4_};
        for (Profet *channel : auxiliary_channels)
            update_sense_fault(channel_index++, *channel, channel->read_current_sample());
    }

    if (fan2_reading.current_amps < 0.0f)
    {
        LOG_INF("Current sense: fan2 %s, raw=%d, Vadc=%.4f V, current unavailable during PROFET fault (S4 ch1)",
                fan2_.is_enabled() ? "ON" : "OFF", fan2_reading.raw_adc, (double)fan2_reading.voltage_v);
    }
    else
    {
        LOG_INF("Current sense: fan2 %s, raw=%d, Vadc=%.4f V, %.3f A (S4 ch1, PA4/ADC1_INP18)",
                fan2_.is_enabled() ? "ON" : "OFF", fan2_reading.raw_adc,
                (double)fan2_reading.voltage_v, (double)fan2_reading.current_amps);
    }
}

void PowerManager::update_sense_fault(size_t index, Profet &channel, const ProfetCurrentReading &reading)
{
    if (index >= SENSE_CHANNEL_COUNT || reading.raw_adc < 0 || reading.voltage_v < 0.0f)
        return;

    SenseFaultState &state = sense_fault_states_[index];
    if (reading.voltage_v >= SENSE_FAULT_ASSERT_V)
    {
        state.low_samples = 0;
        if (!state.active && ++state.high_samples >= SENSE_FAULT_CONFIRM_SCANS)
        {
            state.active = true;
            LOG_ERR("First PROFET sense fault on %s: ADC=%d, Vadc=%.3f V", channel.name(), reading.raw_adc,
                    (double)reading.voltage_v);

            if (!state.reset_attempted)
            {
                state.reset_attempted = true;
                state.restore_enabled = channel.is_enabled();
                state.channel = &channel;
                state.reset_start_ms = k_uptime_get();
                const int disable_ret = channel.disable();
                if (disable_ret == 0)
                {
                    LOG_INF("[%s] PROFET latch reset: gate low for %lld ms", channel.name(),
                            static_cast<long long>(PROFET_LATCH_RESET_LOW_MS));
                    state.reset_in_progress = true;
                    const int schedule_ret = k_work_reschedule(&state.reset_work, K_MSEC(PROFET_LATCH_RESET_LOW_MS));
                    if (schedule_ret < 0)
                    {
                        state.reset_in_progress = false;
                        LOG_ERR("[%s] failed to schedule PROFET gate restore: %d", channel.name(), schedule_ret);
                        if (state.restore_enabled)
                        {
                            const int enable_ret = channel.enable();
                            if (enable_ret != 0)
                                LOG_ERR("[%s] failed to restore gate after scheduling error: %d", channel.name(),
                                        enable_ret);
                        }
                    }
                    else
                    {
                        LOG_INF("[%s] gate restore queued on Zephyr system workqueue (status=%d)", channel.name(),
                                schedule_ret);
                    }
                }
                else
                {
                    LOG_ERR("[%s] PROFET latch reset skipped: gate could not be driven low (%d)", channel.name(),
                            disable_ret);
                }
            }
        }
        return;
    }

    if (reading.voltage_v <= SENSE_FAULT_CLEAR_V)
    {
        state.high_samples = 0;
        if (state.active && ++state.low_samples >= SENSE_FAULT_CONFIRM_SCANS)
        {
            state.active = false;
            state.low_samples = 0;
            if (!state.reset_in_progress)
                state.reset_attempted = false;
        }
        return;
    }

    state.low_samples = 0;
    if (!state.active)
        state.high_samples = 0;
}

void PowerManager::latch_reset_work_handler(struct k_work *work)
{
    struct k_work_delayable *delayable = k_work_delayable_from_work(work);
    SenseFaultState *state = CONTAINER_OF(delayable, SenseFaultState, reset_work);
    Profet *channel = state->channel;
    if (!channel)
    {
        LOG_ERR("PROFET latch reset work has no channel");
        state->reset_in_progress = false;
        return;
    }

    const int64_t low_elapsed_ms = k_uptime_get() - state->reset_start_ms;
    LOG_INF("[%s] PROFET gate restore callback: enabled_before_reset=%d, gate_low=%lld ms", channel->name(),
            state->restore_enabled, static_cast<long long>(low_elapsed_ms));
    int enable_ret = 0;
    if (state->restore_enabled)
        enable_ret = channel->enable();
    state->reset_in_progress = false;
    if (!state->active)
        state->reset_attempted = false;
    if (enable_ret != 0)
    {
        LOG_ERR("[%s] failed to restore gate after latch reset: %d", channel->name(), enable_ret);
        return;
    }

    LOG_INF("[%s] PROFET latch reset complete: gate low %lld ms; channel %s", channel->name(),
            static_cast<long long>(low_elapsed_ms), state->restore_enabled ? "re-enabled" : "left off");
}

/* ========================================================================== */
/* apply_one() — private                                                       */
/* ========================================================================== */

int PowerManager::apply_one(Profet &ch, bool enable)
{
    if (enable == ch.is_enabled())
        return 0;
    return enable ? ch.enable() : ch.disable();
}
