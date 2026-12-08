#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "hardware.h"
#include "system.h"
#include "vehicle_state.h"

LOG_MODULE_REGISTER(main);

int main(void)
{
    LOG_INF("REACHED MAIN"); /* add this first */
    k_busy_wait(100000);
    LOG_INF("AFTER WAIT");

    LOG_INF("***PDM ENTERED MAIN***");

    static VehicleState vehicle;
    static Hardware hardware(vehicle);
    static System system;
    LOG_INF("=== PDM Starting ===");

    if (system.init() != 0)
    {
        LOG_ERR("System init failed!");
        return -1;
    }

    if (hardware.init() != 0)
    {
        LOG_ERR("Hardware init failed!");
        return -2;
    }

    if (hardware.power_mgr.enable_all() != 0)
    {
        LOG_ERR("Failed to enable all profets");
        return -3;
    }

    // Start diagnostics monitoring
    if (system.start_diagnostics(&hardware) != 0)
    {
        LOG_ERR("Failed to start diagnostics!");
        return -3;
    }

    LOG_INF("=== PDM Ready, all PROFETs ON ===");

    while (1)
    {
        hardware.led_green.toggle();
        k_msleep(500);
    }
}
