#include "../display/display_config.h"

#if AD1X_DISPLAY_LEGACY_UI
#include "ui_api.h"
#include "charge.h"
#include "atomize_app.h"
#include "led.h"
#include "msg.h"
#include "../display/display_port.h"
#include "../display/ui_task.h"

ui_atomizer_state_t atomizer_var;

/* This display project has no charge sensor or product LED driver. */
__attribute__((weak)) u8 get_charging_flag(void)
{
    return 0;
}

__attribute__((weak)) u32 get_battery_percent_for_disp(void)
{
    return 0;
}

__attribute__((weak)) void led_change_mode(u8 mode, u8 flash_times)
{
    (void)mode;
    (void)flash_times;
}

void toy_ui_app(void)
{
    if (ui_init() == 0) {
        ui_core_init();
        ui_load_img();
        if (page_manage_array[PAGE_POWERON]) {
            ui_main_msg_deal(MSG_UI_POWERON);
            if (!ui_legacy_display_failed()) display_port_backlight(1);
            while (!ui_legacy_display_failed()) {
                int msg[1 << MSG_PARAM_BIT_LEN];
                display_port_watchdog();
#if UI_API_TRACE_ENABLE
                ui_api_trace_poll();
#endif
                ui_main_timer_process();
                if (get_msg(sizeof(msg) / sizeof(msg[0]), msg) == MSG_NO_ERROR &&
                    msg[0] > MSG_UI_MIN && msg[0] < MSG_UI_MAX) {
                    ui_main_msg_deal(msg[0]);
                }
            }
        }
    }

    display_port_backlight(0);
    display_port_error("Legacy UI panel, resources or transfer failed");
    for (;;) display_port_watchdog();
}
#endif
