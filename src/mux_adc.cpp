// mux_adc.cpp
#include "mux_adc.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(mux_adc);

/* ========================================================================== */

int MuxAdcChannel::init(GpioPin *s0, GpioPin *s1, AdcChannel *adc, const char *name)
{
    if (!s0 || !s1 || !adc || !s0->is_initialized() || !s1->is_initialized())
    {
        LOG_ERR("[mux %s] NULL argument passed to init", name);
        return -1;
    }

    s0_   = s0;
    s1_   = s1;
    adc_  = adc;
    name_ = name;

    /* Park select lines at channel 0 on startup */
    int ret = select(0);
    if (ret != 0)
        return ret;

    initialized_ = true;
    LOG_INF("[mux %s] initialized", name_);
    return 0;
}

/* -------------------------------------------------------------------------- */

int MuxAdcChannel::select(uint8_t channel)
{
    /* channel is 2 bits: bit0 → S0, bit1 → S1 */
    int ret = s0_->set(channel & 0x01U);
    if (ret != 0)
        return ret;
    ret = s1_->set((channel >> 1U) & 0x01U);
    if (ret != 0)
        return ret;

    /* Wait for signal to settle through mux + the 220 pF sense filter. */
    k_busy_wait(SETTLE_US);
    return 0;
}

/* -------------------------------------------------------------------------- */

int16_t MuxAdcChannel::read_raw(uint8_t channel)
{
    if (!initialized_)
    {
        LOG_ERR("[mux %s] not initialized", name_);
        return -1;
    }
    if (channel > 3U)
    {
        LOG_ERR("[mux %s] channel %u out of range (0-3)", name_, channel);
        return -1;
    }

    if (select(channel) != 0)
        return -1;
    return adc_->read_raw();
}

/* -------------------------------------------------------------------------- */

float MuxAdcChannel::read_voltage(uint8_t channel)
{
    if (!initialized_)
    {
        LOG_ERR("[mux %s] not initialized", name_);
        return -1.0f;
    }
    if (channel > 3U)
    {
        LOG_ERR("[mux %s] channel %u out of range (0-3)", name_, channel);
        return -1.0f;
    }

    if (select(channel) != 0)
        return -1.0f;
    return adc_->read_voltage();
}

float MuxAdcChannel::voltage_from_raw(int16_t raw) const
{
    if (!initialized_ || !adc_)
        return -1.0f;
    return adc_->voltage_from_raw(raw);
}
