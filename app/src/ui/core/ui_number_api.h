#ifndef UI_NUMBER_API_H
#define UI_NUMBER_API_H

#ifndef UI_CORE_H
#include "ui_core.h"
#endif

#define UI_NUMBER_BINDING_MANUAL 0
#define UI_NUMBER_BINDING_BATTERY 1
#define UI_NUMBER_BINDING_OIL 2

/* 按导出的 UI_NUMBER_<页面符号>_<控件标识> 更新数字。下一次刷新时显示。 */
bool ui_number_set(ui_page_t *page, img_id_t id, int value);
bool ui_numbers_has_binding(ui_page_t *page, u8 binding);
void ui_numbers_set_binding(ui_page_t *page, u8 binding, int value);
void ui_numbers_init_slot(ui_page_t *page, img_id_t slot);
bool ui_page_uses_editor_layout(ui_page_t *page);

#endif
