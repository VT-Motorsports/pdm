// profet.cpp
#include "profet.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(profet);

/* ========================================================================== */

Profet::Profet(const char *name, float k_ilis, float r_sense) : name_(name), k_ilis_(k_ilis), r_sense_(r_sense)
{
}

/* ========================================================================== */
/* Initialisation                                                              */
/* ========================================================================== */

int Profet::init(GpioPin *gate)
{
    if (!gate)
    {
        LOG_ERR("[%s] gate pin is NULL", name_);
        return -1;
    }
    gate_ = gate;
    sense_mode_ = SenseMode::NONE;
    initialized_ = true;
    LOG_INF("[%s] initialized (no current sense)", name_);
    return 0;
}

int Profet::init(GpioPin *gate, AdcChannel *adc)
{
    if (!gate || !adc)
    {
        LOG_ERR("[%s] NULL argument in init(gate, adc)", name_);
        return -1;
    }
    gate_ = gate;
    direct_adc_ = adc;
    sense_mode_ = SenseMode::DIRECT;
    initialized_ = true;
    LOG_INF("[%s] initialized (direct ADC sense)", name_);
    return 0;
}

int Profet::init(GpioPin *gate, MuxAdcChannel *mux, uint8_t mux_channel)
{
    if (!gate || !mux)
    {
        LOG_ERR("[%s] NULL argument in init(gate, mux, ch)", name_);
        return -1;
    }
    if (mux_channel > 3U)
    {
        LOG_ERR("[%s] mux_channel %u out of range", name_, mux_channel);
        return -2;
    }
    gate_ = gate;
    mux_ = mux;
    mux_channel_ = mux_channel;
    sense_mode_ = SenseMode::MUXED;
    initialized_ = true;
    LOG_INF("[%s] initialized (mux '%s' ch%u)", name_, mux->name(), mux_channel);
    return 0;
}

/* ========================================================================== */
/* Control                                                                     */
/* ========================================================================== */

int Profet::enable()
{
    if (!initialized_)
    {
        LOG_ERR("[%s] not initialized", name_);
        return -1;
    }

    int ret = gate_->set(true);
    if (ret != 0)
    {
        LOG_ERR("[%s] gate assert failed: %d", name_, ret);
        return ret;
    }
    enabled_ = true;
    LOG_DBG("[%s] enabled", name_);
    return 0;
}

int Profet::enable_cls()
{
    if (!initialized_)
    {
        LOG_ERR("[%s] not initialized", name_);
        return -1;
    }
    if (enabled_)
        return 0;

    /* BTG7003A/BTG7016A enter CLS from a 22-38 kHz, 30-70% PWM at IN.
     * Use 31.25 kHz nominal (16 us high/low) for 2,000 cycles, then hold
     * IN high for normal operation. The ~64 ms train stays below tCLS(max)
     * = 100 ms with margin for GPIO call overhead.
     */
    constexpr uint16_t CLS_CYCLES = 2000U;
    constexpr int32_t CLS_HALF_PERIOD_US = 16;

    int ret = gate_->set(false);
    if (ret != 0)
        return ret;

    for (uint16_t cycle = 0; cycle < CLS_CYCLES; ++cycle)
    {
        ret = gate_->set(true);
        if (ret != 0)
        {
            gate_->set(false);
            return ret;
        }
        k_busy_wait(CLS_HALF_PERIOD_US);

        ret = gate_->set(false);
        if (ret != 0)
            return ret;
        k_busy_wait(CLS_HALF_PERIOD_US);
    }

    ret = gate_->set(true);
    if (ret != 0)
        return ret;
    enabled_ = true;
    LOG_INF("[%s] CLS startup complete; IN held high", name_);
    return 0;
}

int Profet::disable()
{
    if (!initialized_)
    {
        LOG_ERR("[%s] not initialized", name_);
        return -1;
    }

    int ret = gate_->set(false);
    if (ret != 0)
    {
        LOG_ERR("[%s] gate deassert failed: %d", name_, ret);
        return ret;
    }
    enabled_ = false;
    LOG_DBG("[%s] disabled", name_);
    return 0;
}

int Profet::toggle()
{
    return enabled_ ? disable() : enable();
}

/* ========================================================================== */
/* Current sensing                                                             */
/* ========================================================================== */

int16_t Profet::read_current_raw()
{
    switch (sense_mode_)
    {
    case SenseMode::DIRECT:
        return direct_adc_->read_raw();

    case SenseMode::MUXED:
        return mux_->read_raw(mux_channel_);

    default:
        return -1;
    }
}

float Profet::read_current_amps()
{
    return read_current_sample().current_amps;
}

ProfetCurrentReading Profet::read_current_sample()
{
    ProfetCurrentReading reading{-1, -1.0f, -1.0f};
    if (sense_mode_ == SenseMode::NONE)
        return reading;

    switch (sense_mode_)
    {
    case SenseMode::DIRECT:
        reading.raw_adc = direct_adc_->read_raw();
        reading.voltage_v = direct_adc_->voltage_from_raw(reading.raw_adc);
        break;

    case SenseMode::MUXED:
        reading.raw_adc = mux_->read_raw(mux_channel_);
        reading.voltage_v = mux_->voltage_from_raw(reading.raw_adc);
        break;

    default:
        return reading;
    }

    if (reading.voltage_v < 0.0f || k_ilis_ <= 0.0f)
        return reading;

    // I_LOAD = (V_IS / R_SENSE) * kILIS
    reading.current_amps = (reading.voltage_v / r_sense_) * k_ilis_;
    LOG_DBG("[%s] raw=%d V_IS=%.4f V I_LOAD=%.3f A", name_, reading.raw_adc,
            (double)reading.voltage_v, (double)reading.current_amps);
    return reading;
}
