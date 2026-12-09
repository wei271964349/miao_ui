#ifndef _UI_ANIM_H
#define _UI_ANIM_H

#include "includes.h"
#include "ui_core.h"

/* 暂放在ui_core.h，后续整理代码框架再放到其他文件 */
typedef struct {
    ui_page_t *page_start;
    ui_page_t *page_charge;
    ui_page_t *page_turbo;
    ui_page_t *page_static_info;
    ui_page_t *page_puff_moment;
} page_manage_t;
extern page_manage_t page_manage;


void ui_set_img_hidden(ui_page_t *page, img_id_t id, bool hidden);
void ui_anim_refr(bool restart);

/* ui_anim_start_refresh 动画自动刷新，帧率由 ui_config.h 的 UI_REFRESH_HZ 设置 */
u8 ui_anim_start_auto_refr_active(void);    //是否正在自动刷新
u8 ui_anim_start_refr_tick(void);           //10ms调用一次，返回1表示刷一帧

#endif
