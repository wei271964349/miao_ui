#ifndef __UI_MAIN_H
#define __UI_MAIN_H


#include "includes.h"
#include "ui_config.h"
#include "core/ui_core.h"

#define UI_TIMER_TICK_MS          10
/* ui_period uses this reserved value for fractional animation timing. */
#define UI_ANIM_REFRESH_PERIOD     0xffffffffu
#define UI_REFRESH_PHASE_STEP      (UI_REFRESH_HZ * UI_TIMER_TICK_MS)
#if UI_REFRESH_HZ < 1 || UI_REFRESH_PHASE_STEP > 1000
#error UI_REFRESH_HZ is outside the UI timer range
#endif

/* Fractional timing gives 30 requests per second with 4, 3, 3 ticks at 30 Hz. */
static inline u8 ui_refresh_phase_tick(u16 *phase)
{
    *phase += UI_REFRESH_PHASE_STEP;
    if (*phase < 1000) {
        return 0;
    }
    *phase -= 1000;
    return 1;
}


/* 固件内部页号。编辑器导出的页面资源 ID 在 ui_main.c 中与它对应。 */
enum {
    PAGE_MAIN = 1,
    PAGE_FIRE,
    PAGE_SMOKING,
    PAGE_POWERON,
    PAGE_POWEROFF,
    PAGE_CHARGE,
    PAGE_WARNING,
    PAGE_TURBO,
    PAGE_PUFF_MOMENT,
    PAGE_ANIM,
    PAGE_MAX,
};
/* 保存已准备或正在显示的页面。切页后需要重新取页面指针。 */
extern ui_page_t* page_manage_array[PAGE_MAX];

typedef struct __UI_VAR{
    u32 cur_ui_page;
    u32 ui_cnt ;
    u32  ui_period ; // timer ticks, or UI_ANIM_REFRESH_PERIOD
    u32  ui_timeout ;
    u32 ui_pic_index ; // frame index
    u32 main_page_cnt;
}_UI_VAR;
extern _UI_VAR ui_main_var;


//系统颜色值
#define COLOR_R 	0xF800 //red 红色
#define COLOR_G 	0x07E0 //Green 绿色
#define COLOR_B 	0x001F //blue 蓝色
#define COLOR_Y 	COLOR_R|COLOR_G //yellow 黄色
#define COLOR_P 	COLOR_R|COLOR_B //Purple 紫色
#define COLOR_C 	COLOR_G|COLOR_B //Cyan 青色 蓝绿色
#define COLOR_W 	COLOR_R|COLOR_G|COLOR_B //White 白色
#define COLOR_GREY1 (15<<11)|(31<<5)|(15<<0) //grey  灰色
#define COLOR_GREY 	(22<<11)|(44<<5)|(22<<0) //grey  灰色 RGB=179,179,179
#define COLOR_G1 	(10<<11)|(57<<5)|(10<<0) //绿色
#define COLOR_Y1 	(31<<11)|(44<<5)|(10<<0) //黄色
#define COLOR_B1 	( 0<<11)|(20<<5)|(31<<0) //蓝色 255,66,0 66/256*64=16.5
#define COLOR_BACK 	( 0x0000) //黑色


void ui_load_img(void);

enum ui_page_change_result {
    UI_PAGE_UNAVAILABLE = -1,
    UI_PAGE_CHANGED = 0,
    UI_PAGE_ALREADY_ACTIVE = 1,
};

/* 在 UI 任务内调用。切页成功后立即刷新，返回值见 ui_page_change_result。 */
int ui_change_page(u8 page_index);



void ui_main_page_to_powerdown_check(void);



#endif
