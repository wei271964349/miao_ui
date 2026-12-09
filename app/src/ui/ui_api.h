#ifndef _UI_API_H_
#define _UI_API_H_

#include "includes.h"
#include "app_config.h"
#include "ui_main.h"


int ui_init(void);
void lcd_power_ctrl(u8 en);

void ui_status_clear(void);
void ui_status_set(u32 cnt, u32 period, u32 timeout);
int ui_main_refresh(void);
/* UI 任务收到业务消息后，从这里决定切页或刷新。 */
int ui_main_msg_deal(int msg);
void ui_main_timer_process(void);
#if UI_API_TRACE_ENABLE
/* 高频调用按实际顺序汇总，同一个函数在一轮内只记录一次。 */
enum ui_trace_function {
    TRACE_ADD_NUMBERS,
    TRACE_FORMAT_PERCENT,
    TRACE_MAIN_NUMBER,
    TRACE_UPDATE_NUMBERS,
    TRACE_READ_DEMO_PERCENT,
    TRACE_PAGE_DEMO_NUMBERS,
    TRACE_SHOW_RESOURCE,
    TRACE_MAIN,
    TRACE_POWER_ON,
    TRACE_POWER_OFF,
    TRACE_WARNING,
    TRACE_TURBO,
    TRACE_CUSTOM,
    TRACE_ATOMIZING,
    TRACE_CHARGE,
    TRACE_TIMER_PROCESS,
    TRACE_MAIN_REFRESH,
    TRACE_POWERDOWN_CHECK,
    TRACE_REFRESH_MESSAGE,
    TRACE_FUNCTIONS,
};

void ui_api_trace_call(enum ui_trace_function function, const char *name);
void ui_api_trace_poll(void);
#define UI_API_TRACE(function) ui_api_trace_call(function, __func__)
#else
#define UI_API_TRACE(function) ((void)0)
#endif

/* 页面准备：根据需要补充旧布局的数字控件。 */
void ui_page_add_numbers(ui_page_t **page);
/* 更新主页所绑定的电量和油量数字，下一次刷新时显示。 */
void ui_page_main_number(u8 bat_percent, u8 oil_percent);
/* 供旧动画流程更新当前页的演示数字。 */
void ui_page_update_numbers(void);
/* UI 任务内按导出的页面资源 ID 切页。目标页装载成功时返回 true。 */
bool ui_show_resource_page(img_id_t resource_id);

/* 各页面的刷新入口，由 ui_main_refresh() 调用。 */
void ui_page_main(void);
void ui_page_power_on(void);
void ui_page_power_off(void);
void ui_page_warning(void);
void ui_page_turbo(void);
void ui_page_custom(void);
void ui_page_atomizing(void);
void ui_page_charge(void);

#endif
