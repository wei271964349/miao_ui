#ifndef AD1X_DISPLAY_H
#define AD1X_DISPLAY_H

#include <stddef.h>
#include <stdint.h>

enum {
    DISPLAY_WIDTH = 320,
    DISPLAY_HEIGHT = 172,
    DISPLAY_STRIP_ROWS = 4,
    DISPLAY_ROW_BYTES = DISPLAY_WIDTH * 2,
    DISPLAY_STRIP_BYTES = DISPLAY_ROW_BYTES * DISPLAY_STRIP_ROWS,
    DISPLAY_MAX_WIDGETS = 32,
};

enum display_play_mode {
    DISPLAY_PLAY_AUTO,
    DISPLAY_PLAY_HOLD,
    DISPLAY_PLAY_ONCE,
    DISPLAY_PLAY_LOOP,
};

enum display_widget_type {
    DISPLAY_WIDGET_IMAGE,
    DISPLAY_WIDGET_NUMBER,
    DISPLAY_WIDGET_Q55,
    DISPLAY_WIDGET_STREAM,
};

enum display_widget_value_source {
    DISPLAY_VALUE_MANUAL,
    DISPLAY_VALUE_FPS,
    DISPLAY_VALUE_BATTERY,
    DISPLAY_VALUE_OIL,
};

struct display_widget {
    uint32_t id;
    uint32_t minimum, maximum, initial;
    /* Q55 控件的 first_image 指向全屏压缩帧表，其余控件指向像素表。 */
    uint16_t first_image, image_count;
    uint16_t x, y, width, height;
    uint16_t action;
    uint8_t type, digits, leading_zero, value_source;
    uint8_t initial_hidden;
};

struct display_widget_state {
    uint32_t value; /* Number value or image frame. */
    uint16_t x;
    uint8_t y, hidden;
};

struct display_page {
    uint32_t id;
    unsigned first_frame;
    unsigned frame_count;
    uint32_t next_page;
    uint16_t first_widget;
    uint8_t widget_count;
    uint8_t play_mode;
};

/* 校验已链接的显示资源并初始化 LCD，0 表示成功。首帧由 UI 任务发送。 */
int ad1x_display_init(void);

/* 解码并显示一帧当前编码的压缩数据，size 为编码数据字节数。 */
int ad1x_display_draw(const uint8_t *frame, size_t size);

/* 按资源表的全局下标显示一张背景，常用于调试。 */
int ad1x_display_draw_frame(unsigned index);

/* 按页内帧号显示背景和控件，state 与本页控件表顺序一致。0 表示成功。 */
int ad1x_display_draw_page(const struct display_page *page, unsigned frame,
                           const struct display_widget_state *state);

/* 按导出的页面资源 ID 查找有效页面，查不到时返回 NULL。 */
const struct display_page *ad1x_display_find_page(uint32_t id);

/* 返回上电页面，优先开机页，其次尝试资源表首项。 */
const struct display_page *ad1x_display_start_page(void);

/* 返回当前页的只读控件表，长度为 page->widget_count。 */
const struct display_widget *ad1x_display_widgets(const struct display_page *page);

/* Overlay receives a writable RGB565 rectangle in LCD byte order. */
typedef void (*display_overlay_fn)(void *context, uint8_t *pixels, unsigned x, unsigned y,
                                  unsigned width, unsigned height);
int ad1x_display_draw_with_overlay(const struct display_page *page, unsigned frame,
                                  display_overlay_fn overlay, void *context);
int ad1x_display_draw_q55_widget(const struct display_widget *widget, unsigned frame,
                                display_overlay_fn overlay, void *context);
/* 压缩控件使用当前资源包已有的解码器，first_image 指向压缩帧表。 */
int ad1x_display_is_stream_widget(const struct display_widget *widget);
void ad1x_display_compose_widget(uint8_t *out, unsigned left, unsigned top, unsigned width,
                                 unsigned height, const struct display_widget *widget,
                                 int x, int y, unsigned value);
const struct display_widget *ad1x_display_find_widget(uint32_t id);

/* 返回屏幕坐标命中的顶层可见交互控件的动作 ID。0 表示没有命中。 */
uint16_t ad1x_display_hit_action(const struct display_page *page,
                                 const struct display_widget_state *state, unsigned x, unsigned y);

#endif
