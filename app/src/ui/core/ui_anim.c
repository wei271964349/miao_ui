#include "../../display/display_config.h"
#if AD1X_DISPLAY_LEGACY_UI

#include "includes.h"
#include "ui_core.h"
#include "ui_anim.h"
#include "ui_main.h"
#include "../ui_api.h"
#include "../all_image_id.h"

#define LOG_TAG_CONST UI
#define LOG_TAG "[UI_ANIM]"
#include "log.h"

/*
 * ui_anim_start_refresh 自动刷新
 * 该动画一旦开始播放，就由10ms的UI定时器自动续帧，不再依赖外部post刷新消息。
 * 刷新率与普通页面共用 UI_REFRESH_HZ。
 * 显示的页面被切走后自动停止，不影响其它页面的刷新流程。
 */
static volatile u8 ui_anim_start_auto_refr = 0;     // 1: 正在自动刷新
static u16 ui_anim_start_refr_phase = 0;

/* 是否处于自动刷新状态(只在start动画页还在显示时有效) */
u8 ui_anim_start_auto_refr_active(void)
{
    if (!ui_anim_start_auto_refr) {
        ui_anim_start_refr_phase = 0;
        return 0;
    }
    if (!ui_get_disp_drv() || ui_get_disp_drv()->disp_page != page_manage_array[PAGE_POWERON]) {
        // 页面已经切走，停止自动刷新，把刷新交还给正常页面流程
        ui_anim_start_auto_refr = 0;
        ui_anim_start_refr_phase = 0;
        return 0;
    }
    return 1;
}

/* 由10ms的UI定时器调用，返回1表示该刷新一帧 */
u8 ui_anim_start_refr_tick(void)
{
    if (!ui_anim_start_auto_refr_active()) {
        return 0;
    }
    return ui_refresh_phase_tick(&ui_anim_start_refr_phase);
}

/* 设置控件隐藏 */
void ui_set_img_hidden(ui_page_t *page, img_id_t id, bool hidden)
{
    if (hidden == true)
        ui_img_add_state(page, id, UI_OBJ_STATE_HIDDEN);
    else 
        ui_img_del_state(page, id, UI_OBJ_STATE_HIDDEN);
}

void ui_anim_key_msg_deal()
{
    /* 控件隐藏测试 */
    // static u8 flag = 0;
    // if (flag) {
    //     ui_set_img_hidden(page_manage.page_main, FUEL, 1);
    //     flag = 0;
    // } else {
    //     ui_set_img_hidden(page_manage.page_main, FUEL, 0);
    //     flag = 1;
    // }

    static const u8 test_pages[] = {PAGE_POWERON, PAGE_TURBO, PAGE_CHARGE, PAGE_MAIN, PAGE_PUFF_MOMENT};
    static u8 page_cnt = 1;
    if (ui_change_page(test_pages[page_cnt]) >= 0) ui_anim_refr(true);
    page_cnt = (page_cnt + 1) % ARRAY_SIZE(test_pages);
}

void ui_anim_static_info_refresh(bool restart)
{
    static u16 cnt = 0;
    ui_page_update_numbers();
    if (restart)
        cnt = 0;
    ui_obj_img_set_src(page_manage_array[PAGE_MAIN], BACKGROUND_PIC, cnt);
    cnt++;
    if (cnt >= ui_obj_img_get_number(page_manage_array[PAGE_MAIN], BACKGROUND_PIC))
        cnt = 0;
}

void ui_anim_start_refresh(bool restart)
{
    static u16 cnt = 0;
    ui_page_t *page = page_manage_array[PAGE_POWERON];
    if (page == NULL) {
        return;
    }
    ui_page_update_numbers();
    if (restart) {
        cnt = 0;
        ui_anim_start_refr_phase = 0;
    }
    ui_obj_img_set_src(page, page->pic->id, cnt);
    cnt++;
    if (cnt >= page->pic->number)
        cnt = 0;
    // 使能自动续帧，之后由10ms定时器按 UI_REFRESH_HZ 自动刷新
    ui_anim_start_auto_refr = 1;
}

void ui_anim_turbo_on_refresh(bool restart)
{
    static u16 cnt = 0;
    if (restart)
        cnt = 0;
    ui_obj_img_set_src(page_manage_array[PAGE_TURBO], TURBO_ON_PIC, cnt);
    cnt++;
    if (cnt >= ui_obj_img_get_number(page_manage_array[PAGE_TURBO], TURBO_ON_PIC))
        cnt = 0;
}

void ui_anim_charge_refresh(bool restart)
{
    static u8 cnt = 0;
    if (restart)
        cnt = 0;
    ui_obj_img_set_src(page_manage_array[PAGE_CHARGE], CHARGE_PIC, cnt);
    cnt++;
    if (cnt >= ui_obj_img_get_number(page_manage_array[PAGE_CHARGE], CHARGE_PIC))
        cnt = 0;
}

void ui_anim_puff_moment_refresh(bool restart)
{
    static u16 cnt = 0;
    if (restart)
        cnt = 0;
    ui_obj_img_set_src(page_manage_array[PAGE_PUFF_MOMENT], PUFF_MOMENT_PIC, cnt);
    cnt++;
    if (cnt >= ui_obj_img_get_number(page_manage_array[PAGE_PUFF_MOMENT], PUFF_MOMENT_PIC))
        cnt = 0;
}

void ui_anim_refr(bool restart)
{
    disp_drv_t *disp = ui_get_disp_drv();
    if (!disp || !disp->disp_page) {
        return;
    }

    if (disp->disp_page == page_manage_array[PAGE_POWERON]) {
        ui_anim_start_refresh(restart);
    } else if (disp->disp_page == page_manage_array[PAGE_MAIN]){
        ui_anim_static_info_refresh(restart);
    } else if (disp->disp_page == page_manage_array[PAGE_TURBO]) {
        ui_anim_turbo_on_refresh(restart);
    } else if (disp->disp_page == page_manage_array[PAGE_CHARGE]) {
        ui_anim_charge_refresh(restart);
    } else if (disp->disp_page == page_manage_array[PAGE_PUFF_MOMENT]) {
        ui_anim_puff_moment_refresh(restart);
    } else {
        return;
    }
    ui_refr(ui_get_disp_drv());
}

#endif
