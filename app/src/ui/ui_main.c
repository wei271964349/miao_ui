#include "../display/display_config.h"
#if AD1X_DISPLAY_LEGACY_UI

#include "ui_api.h"
#include "msg.h"
#include "charge.h"
#include "core/ui_anim.h"
#include "core/ui_ll.h"
#include "atomize_app.h"
#include "all_image_id.h"
#include "led.h"
#include "../display/display.h"
#include "../display/display_port.h"

#undef _DEBUG_H_
#define LOG_TAG_CONST       UI_MAIN          //修改成文件名
#define LOG_TAG             "[UI_MAIN]"
#include "ui_log.h"
#define LOG_v(t)  log_tag_const_v_ ## t
#define LOG_i(t)  log_tag_const_i_ ## t
#define LOG_d(t)  log_tag_const_d_ ## t
#define LOG_w(t)  log_tag_const_w_ ## t
#define LOG_e(t)  log_tag_const_e_ ## t
#define LOG_c(t)  log_tag_const_c_ ## t
#define LOG_tag(tag, n) n(tag)
const char LOG_tag(LOG_TAG_CONST,LOG_v) AT(.LOG_TAG_CONST) = 0;
const char LOG_tag(LOG_TAG_CONST,LOG_i) AT(.LOG_TAG_CONST) = 1; //log_info
const char LOG_tag(LOG_TAG_CONST,LOG_d) AT(.LOG_TAG_CONST) = 0; //log_debug
const char LOG_tag(LOG_TAG_CONST,LOG_w) AT(.LOG_TAG_CONST) = 1;
const char LOG_tag(LOG_TAG_CONST,LOG_e) AT(.LOG_TAG_CONST) = 1;
const char LOG_tag(LOG_TAG_CONST,LOG_c) AT(.LOG_TAG_CONST) = 1;

_UI_VAR ui_main_var;
ui_page_t *page_manage_array[PAGE_MAX];

/* 控制 LCD 供电，en 为 0 时关闭，为 1 时开启。 */
void lcd_power_ctrl(u8 en)
{
    UI_LOG_INFO(" %s: enabled=%u\r\n", __func__, (unsigned)en);
    display_port_power(en);
}

/* 清空页面播放状态并初始化显示，返回 0 表示成功。 */
int ui_init(void)
{
    UI_LOG_INFO(" %s: initializing display\r\n", __func__);
    ui_status_clear();
    int result = ad1x_display_init();
    UI_LOG_INFO(" %s: result=%d\r\n", __func__, result);
    return result;
}

/* 选择该页的背景资源，再装入编辑器导出的控件布局。 */
static bool ui_prepare_page(u8 page_index)
{
    UI_LOG_INFO(" %s: page=%u\r\n", __func__, (unsigned)page_index);
    ui_page_t **page = &page_manage_array[page_index];
    if (*page != NULL) {
        return true;
    }

    /* 左边是固件页号，右边是编辑器导出的背景资源 ID。 */
    static const img_id_t page_resources[PAGE_MAX] = {
        [PAGE_MAIN] = BACKGROUND_PIC,
        [PAGE_POWEROFF] = POWER_OFF_PIC,
        [PAGE_CHARGE] = CHARGE_PIC,
        [PAGE_WARNING] = ERROR_PIC,
        [PAGE_TURBO] = TURBO_ON_PIC,
        [PAGE_PUFF_MOMENT] = PUFF_MOMENT_PIC,
    };
    img_id_t background_id = page_resources[page_index];
    if (page_index == PAGE_POWERON) {
        /* 优先使用开机页，缺省时使用资源表的第一页。 */
        background_id = ui_power_on_slot();
    } else if (page_index == PAGE_PUFF_MOMENT) {
        if (ad1x_display_find_page(PUFF_MOMENT_PIC) == NULL) {
            background_id = TURBO_ON_PIC;
        }
    }

    if (background_id == 0) {
        return false;
    }
    UI_LOG_INFO(" %s: page=%u resource=0x%08x\r\n", __func__, (unsigned)page_index,
             (unsigned)background_id);
    if (!ui_project_load_page(page, background_id)) {
        return false;
    }

    /* 普通吸烟页可多装一套 Turbo 背景，默认先隐藏。 */
    if (background_id == PUFF_MOMENT_PIC && page_index == PAGE_PUFF_MOMENT) {
        if (ad1x_display_find_page(TURBO_ON_PIC) != NULL) {
            if (!ui_page_add_alternate(*page, TURBO_ON_PIC)) {
                freeList(page);
                return false;
            }
            ui_set_img_hidden(*page, TURBO_ON_PIC, true);
        }
    }
    if (page_index == PAGE_POWERON || page_index == PAGE_MAIN) {
        ui_page_add_numbers(page);
    }
    return true;
}

/* 上电先准备开机画面，收到开机消息后才显示。 */
void ui_load_img(void)
{
    UI_LOG_INFO(" %s: preparing power-on page\r\n", __func__);
    ui_prepare_page(PAGE_POWERON);
}

static u32 ui_refresh_phase;
static u32 ui_refresh_tick;

/* 以当前时刻为起点，重新计算下一次刷新时间。 */
static void ui_restart_timer(void)
{
    ui_refresh_phase = 0;
    ui_refresh_tick = display_port_ticks();
    UI_LOG_INFO(" %s: tick=%u\r\n", __func__, (unsigned)ui_refresh_tick);
}

/* 清空当前页号、帧号和刷新设置，供初始化和切页时使用。 */
void ui_status_clear(void)
{
    UI_LOG_INFO(" %s: previous_page=%u\r\n", __func__, (unsigned)ui_main_var.cur_ui_page);
    ui_main_var.cur_ui_page = 0;
    ui_main_var.ui_pic_index = 0;
    ui_main_var.ui_period = 0;
    ui_main_var.ui_timeout = 0;
    ui_restart_timer();
}

/* 设置刷新周期和超时值，并重新计时。cnt 为兼容旧接口保留。 */
void ui_status_set(u32 cnt, u32 period, u32 timeout)
{
    (void)cnt;
    UI_LOG_INFO(" %s: period=%u timeout=%u\r\n", __func__, (unsigned)period, (unsigned)timeout);
    ui_main_var.ui_period = period;
    ui_main_var.ui_timeout = timeout;
    ui_restart_timer();
}

/* 到刷新时间就发一条消息。错过多个节拍时合并成一次刷新。 */
void ui_main_timer_process(void)
{
    u32 now = display_port_ticks();
    u32 elapsed = now - ui_refresh_tick;
    ui_refresh_tick = now;
    u32 period = ui_main_var.ui_period;
    u32 phase_per_tick = 1;
    if (period == UI_ANIM_REFRESH_PERIOD || ui_anim_start_auto_refr_active()) {
        /* 按 UI_REFRESH_HZ 累加进度，满 1000 就刷新一帧。 */
        period = 1000;
        phase_per_tick = UI_REFRESH_PHASE_STEP;
    }
    if (period == 0 || elapsed == 0) {
        return;
    }
    ui_refresh_phase += elapsed * phase_per_tick;
    if (ui_refresh_phase >= period) {
        UI_API_TRACE(TRACE_TIMER_PROCESS);
        ui_refresh_phase %= period;
        post_msg(1, MSG_UI_REFRESH);
    }
}


/* 根据当前页号调用该页的绘制函数。自动播放中的动画优先刷新。 */
int ui_main_refresh(void)
{
    UI_API_TRACE(TRACE_MAIN_REFRESH);
    /* 自动播放期间由动画接口接管刷新。 */
    if (ui_anim_start_auto_refr_active()) {
        ui_anim_refr(false);
        wdt_clear();
        return 0;
    }
    /* 正常刷新时，只执行当前页面的绘制流程。 */
    switch (ui_main_var.cur_ui_page) {
    case PAGE_POWERON:
        ui_page_power_on();
        break;
    case PAGE_POWEROFF:
        ui_page_power_off();
        break;
    case PAGE_WARNING:
        ui_page_warning();
        break;
    case PAGE_MAIN:
        ui_page_main();
        break;
    case PAGE_CHARGE:
        ui_page_charge();
        break;
    case PAGE_TURBO:
        ui_page_turbo();
        break;
    case PAGE_PUFF_MOMENT:
    case MSG_UI_SMOKING:
        ui_page_atomizing();
        break;
    case MSG_UI_HEAT_POWER:
        break;
    case PAGE_ANIM:
        if (page_manage_array[PAGE_ANIM] != NULL) {
            ui_page_custom();
        } else {
            ui_anim_refr(false);
        }
        break;
    default:
        break;
    }
    wdt_clear();
    return 0;
}

/* 先准备目标页，再切换并刷新。资源加载失败时保留当前页面。 */
int ui_change_page(u8 page_index)
{
    UI_LOG_INFO(" %s: current_page=%u target_page=%u\r\n", __func__,
             (unsigned)ui_main_var.cur_ui_page, (unsigned)page_index);
    if (page_index == 0 || page_index >= PAGE_MAX) {
        UI_LOG_ERROR(" invalid page=%u\r\n", (unsigned)page_index);
        return UI_PAGE_UNAVAILABLE;
    }
    if (!ui_prepare_page(page_index)) {
        UI_LOG_ERROR(" cannot load page=%u, keeping current page\r\n", (unsigned)page_index);
        return UI_PAGE_UNAVAILABLE;
    }
    if (ui_main_var.cur_ui_page == page_index) {
        return UI_PAGE_ALREADY_ACTIVE;
    }

    /* 新页面准备好了，再重置播放状态、设为当前页并显示首帧。 */
    ui_status_clear();
    ui_set_disp_page(page_manage_array[page_index]);
    ui_main_var.cur_ui_page = page_index;
    ui_main_refresh();
    return UI_PAGE_CHANGED;
}


/* 允许主页自动关机时，主页停留达到设定次数就发关机消息。 */
void ui_main_page_to_powerdown_check(void)
{
    UI_API_TRACE(TRACE_POWERDOWN_CHECK);
#if defined(MAIN_PAGE_POWERDOWN_TIME) && (!defined(TCFG_UI_MAIN_KEEP_AWAKE) || !TCFG_UI_MAIN_KEEP_AWAKE)
    if (ui_main_var.cur_ui_page == PAGE_MAIN) {
        ui_main_var.main_page_cnt++;
        if (ui_main_var.main_page_cnt == MAIN_PAGE_POWERDOWN_TIME) {
            UI_LOG_INFO(" %s: main page idle limit reached\r\n", __func__);
            ui_main_var.main_page_cnt = 0;
            post_msg(1, MSG_POWER_OFF);
        }
    } else {
        ui_main_var.main_page_cnt = 0;
    }
#endif
}


/* 业务消息在这里决定切到哪一页。刷新消息只更新当前页面。 */
int ui_main_msg_deal(int msg)
{
    if (msg == MSG_UI_REFRESH) {
        UI_API_TRACE(TRACE_REFRESH_MESSAGE);
    } else {
        UI_LOG_INFO(" %s: msg=%d page=%u\r\n", __func__, msg, (unsigned)ui_main_var.cur_ui_page);
        ui_main_var.main_page_cnt = 0;
    }
    switch (msg) {
    case MSG_UI_REFRESH:
        ui_main_refresh();
        break;
    case MSG_UI_TIMEOUT:
        UI_LOG_INFO(" MSG_UI_TIMEOUT\r\n");
        if (ui_main_var.cur_ui_page == MSG_UI_POWERON) {
            post_msg(1, MSG_UI_MAIN);
        }
        if (ui_main_var.cur_ui_page == MSG_UI_SMOKING) {
            post_msg(1, MSG_UI_MAIN);
        }
        break;
    case MSG_UI_100MS:
        break;
    case MSG_UI_POWERON:
        UI_LOG_INFO(" MSG_UI_POWERON\r\n");
        if (ui_change_page(PAGE_POWERON) == UI_PAGE_ALREADY_ACTIVE) {
            ui_page_power_on();
        }
        ui_main_var.ui_period = UI_ANIM_REFRESH_PERIOD;
        break;
    case MSG_UI_POWEROFF:
        UI_LOG_INFO(" MSG_UI_POWEROFF\r\n");
        if (ui_change_page(PAGE_POWEROFF) == UI_PAGE_ALREADY_ACTIVE) {
            ui_page_power_off();
        }
        ui_main_var.ui_period = UI_ANIM_REFRESH_PERIOD;
        break;
    case MSG_UI_MAIN:
        UI_LOG_INFO(" MSG_UI_MAIN\r\n");
        if (ui_change_page(PAGE_MAIN) == UI_PAGE_ALREADY_ACTIVE) {
            ui_page_main();
        }
        ui_main_var.ui_period = UI_ANIM_REFRESH_PERIOD;
        break;
    case MSG_UI_CHARGE:
        UI_LOG_INFO(" MSG_UI_CHARGE\r\n");
        if (get_charging_flag()) {
            ui_change_page(PAGE_CHARGE);
            ui_main_var.ui_period = UI_ANIM_REFRESH_PERIOD;
        } else {
            post_msg(1, MSG_UI_MAIN);
        }
        break;
    case MSG_UI_SMOKING:
        UI_LOG_INFO(" MSG_UI_SMOKING\r\n");
        if (ui_change_page(PAGE_PUFF_MOMENT) == UI_PAGE_ALREADY_ACTIVE) {
            ui_page_atomizing();
        }
        ui_main_var.ui_period = UI_ANIM_REFRESH_PERIOD;
        break;
    case MSG_UI_HEAT_POWER:
        break;
    case MSG_UI_CMD_CLEAN:
        ui_status_clear();
        break;
    case MSG_UI_ANIM:
        UI_LOG_INFO(" MSG_UI_ANIM\r\n");
        ui_change_page(PAGE_POWERON);
        ui_main_var.ui_period = UI_ANIM_REFRESH_PERIOD;
        break;

    case MSG_UI_CMD_LOWPOWER:
        UI_LOG_INFO(" MSG_UI_CMD_LOWPOWER\r\n");
        led_change_mode(LED_ALL_FLASH,5);
        break;
    case MSG_UI_CMD_OIL_EMPTY:
        UI_LOG_INFO(" MSG_UI_CMD_OIL_EMPTY\r\n");
        led_change_mode(LED_ALL_FLASH,3);
        break;
    case MSG_UI_CMD_SHORT_CRICUIT:
        led_change_mode(LED_ALL_FLASH,5);
        UI_LOG_INFO(" MSG_UI_CMD_SHORT_CRICUIT\r\n");
        break;
    case MSG_UI_SMOKE_OVERTIME:
        post_msg(1, MSG_UI_MAIN);
        led_change_mode(LED_ALL_FLASH,8);
        UI_LOG_INFO(" MSG_UI_SMOKE_OVERTIME\r\n");
        break;
    default:
        break;
    }
    return 0;
}

#endif
