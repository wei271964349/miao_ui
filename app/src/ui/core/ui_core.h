#ifndef UI_CORE_H
#define UI_CORE_H

#include "includes.h"
#include "../all_image_info.h"

typedef u32 img_id_t;
typedef enum {
    UI_OBJ_STATE_HIDDEN = 0,
    UI_OBJ_STATE_PRESS,
    UI_OBJ_STATE_MAX = 7,
} ui_obj_state_t;

/* Legacy page handle. Runtime widgets are private to the display adapter. */
typedef struct ui_page {
    pImageInfo_t pic;
} ui_page_t;

typedef struct {
    ui_page_t *disp_page;
    volatile u8 flushing;
} disp_drv_t;

void ui_core_init(void);
/* 把当前页的背景和可见控件一起画到屏幕。 */
void ui_refr(disp_drv_t *disp);
disp_drv_t *ui_get_disp_drv(void);
u8 ui_get_refr_state(void);
bool ui_legacy_display_failed(void);
u16 ui_obj_img_get_number(ui_page_t *page, img_id_t id);
/* 返回当前场景应播放的图片 ID，包含可见的独立全屏动画控件。 */
img_id_t ui_page_playback_id(ui_page_t *page, img_id_t background_id);
/* 选中背景或图片控件的帧（从 0 开始），有效帧会同时显示该对象。 */
void ui_obj_img_set_src(ui_page_t *page, img_id_t id, u16 num);
/* 按控件 ID 改左上角坐标，使用 pos.x 和 pos.y。下一次刷新时生效。 */
void ui_obj_img_set_pos(ui_page_t *page, img_id_t id, Rect_t pos);
void ui_img_add_by_id(ui_page_t **page, img_id_t id);
/* 用资源控件的位置显示 ASCII 文字。height 是像素高度，color 是 RGB565。 */
void ui_text_add_by_id(ui_page_t **page, img_id_t id, const char *value, u16 height, u16 color);
/* 更换已经添加的 ASCII 文字。两个文字接口都只保存指针，字符串须持续有效。 */
bool ui_obj_text_set(ui_page_t *page, img_id_t id, const char *value);
void ui_img_add_slot_overlays(ui_page_t **page, img_id_t slot);
img_id_t ui_power_on_slot(void);
/* 装载页面的背景和导出的控件布局，成功时写回页面指针。 */
bool ui_project_load_page(ui_page_t **page, img_id_t slot);
bool ui_page_add_alternate(ui_page_t *page, img_id_t slot);
void ui_img_del_by_id(ui_page_t **page, img_id_t id);
void ui_set_disp_page(ui_page_t *page);
void ui_img_add_state(ui_page_t *page, img_id_t id, ui_obj_state_t state);
void ui_img_del_state(ui_page_t *page, img_id_t id, ui_obj_state_t state);
bool ui_img_state_get(ui_page_t *page, img_id_t id, ui_obj_state_t state);

#include "ui_number_api.h"
#endif
