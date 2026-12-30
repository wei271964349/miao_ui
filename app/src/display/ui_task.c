#include "display_config.h"
#if AD1X_DISPLAY_ONLY && !AD1X_DISPLAY_LEGACY_UI

#include "display.h"
#include "all_image_id.h"
#include "display_port.h"
#include "msg.h"
#include "ui_task.h"
#include <limits.h>

#if AD1X_DISPLAY_FPS < 1 || AD1X_DISPLAY_FPS > 100
#error AD1X_DISPLAY_FPS must be between 1 and 100
#endif

enum { UI_TICKS_PER_SECOND = 100 }; /* The display port uses 10 ms ticks. */

_Static_assert(DISPLAY_MAX_WIDGETS <= 32, "Widget playback uses 32-bit masks");
_Static_assert(DISPLAY_HEIGHT <= UINT8_MAX + 1, "Widget Y coordinate must fit in uint8_t");

enum ui_draw_request {
    UI_DRAW_NONE,
    UI_DRAW_NOW,
    UI_DRAW_FIRST,
};

#if AD1X_DISPLAY_TOUCH
/* 一次触摸手势的状态。action 为按下时命中的动作 ID，0 表示没有可触发的动作。 */
struct ui_touch_state {
    uint16_t x; /* 最近一次有效的屏幕坐标，取消手势时也用这组坐标。 */
    uint16_t y;
    uint16_t action;
    uint8_t active;
};
#endif

struct ui_main_page_state {
    uint32_t last_update_tick;
    uint8_t number; /* 0 表示该页的首帧还没准备好。 */
    int8_t step;
};

struct ui_state {
    const struct display_page *page;
    unsigned frame; /* 页内背景帧号，从 0 开始。 */
    unsigned playing;
    unsigned phase; /* 每过一个 tick 累加目标 FPS，累计 100 到达一个帧周期。 */
    uint32_t last_tick; /* 上次播放调度使用的 10 ms tick。 */
    unsigned last_frame; /* 业务指定区间的末帧，包含该帧。 */
    uint32_t widget_playing; /* 每一位对应一个正在播放的图片控件。 */
    uint32_t widget_first_frame; /* 首帧刷出前不推进该控件。 */
    uint8_t prepared, range_active, widget_dirty;
    struct ui_main_page_state main_page;

    /* 屏幕 FPS 控件的统计窗口。进入新页面时重新计数。 */
    uint32_t fps_window_start;
    unsigned fps_frames;
    unsigned fps_enabled;
#if AD1X_DISPLAY_TOUCH
    struct ui_touch_state touch;
#endif
#if AD1X_DISPLAY_TIMING
    /* 串口报告的整帧耗时估算，使用独立的 2 ms 计数。 */
    unsigned measured_frames;
    uint32_t peak_ticks;
#endif
};

/* 保存当前页各控件的状态。下标与当前页的控件描述表一一对应。 */
static struct display_widget_state widget_state[DISPLAY_MAX_WIDGETS];
static uint16_t widget_last_frame[DISPLAY_MAX_WIDGETS];

__attribute__((weak))
void ad1x_ui_on_animation_end(uint32_t page_id, uint32_t target_id)
{
    (void)page_id;
    (void)target_id;
}

#if AD1X_DISPLAY_TOUCH
/*
 * 触摸事件在 UI 任务中回调。业务可在自己的源文件中提供同名实现，
 * 用 action 区分控件，再通过 post_msg 提交切页或控件更新。
 */
__attribute__((weak))
void ad1x_ui_on_touch(uint32_t page_id, enum ui_touch_event event,
                      unsigned x, unsigned y, uint16_t action)
{
    (void)page_id;
    (void)event;
    (void)x;
    (void)y;
    (void)action;
}

/* 结束正在追踪的手势。在切页前调用，让业务收到旧页面的取消事件。 */
static void ui_touch_cancel(struct ui_state *ui)
{
    struct ui_touch_state *touch = &ui->touch;
    if (touch->active) {
        touch->active = 0;
        ad1x_ui_on_touch(ui->page->id, UI_TOUCH_CANCEL, touch->x, touch->y, touch->action);
    }
}

/*
 * 处理 MSG_UI_TOUCH 传入的屏幕坐标。按下时记录命中动作，移动到其他动作
 * 或移出命中区会清除该动作。抬起时动作仍有效，才额外派发 UI_TOUCH_CLICK。
 */
static void ui_handle_touch(struct ui_state *ui, int event, unsigned x, unsigned y)
{
    struct ui_touch_state *touch = &ui->touch;
    if (event == UI_TOUCH_CANCEL) {
        ui_touch_cancel(ui);
        return;
    }
    if (event < UI_TOUCH_DOWN || event > UI_TOUCH_UP) {
        return;
    }
    if (x >= DISPLAY_WIDTH || y >= DISPLAY_HEIGHT) {
        ui_touch_cancel(ui);
        return;
    }
    if (event != UI_TOUCH_DOWN && !touch->active) {
        return;
    }

    uint16_t hit = ad1x_display_hit_action(ui->page, widget_state, x, y);
    if (event == UI_TOUCH_DOWN) {
        ui_touch_cancel(ui);
        touch->active = 1;
        touch->action = hit;
    } else if (touch->action != hit) {
        touch->action = 0;
    }
    touch->x = x;
    touch->y = y;
    touch->active = event != UI_TOUCH_UP;
    ad1x_ui_on_touch(ui->page->id, event, x, y, touch->action);
    if (event == UI_TOUCH_UP && touch->action) {
        ad1x_ui_on_touch(ui->page->id, UI_TOUCH_CLICK, x, y, touch->action);
    }
}
#endif

/* 开始或继续播放时，从当前 tick 重新计一个帧周期。 */
static void ui_reset_clock(struct ui_state *ui)
{
    ui->phase = 0;
    ui->last_tick = display_port_ticks();
}

/* 装载页面默认状态。prepared 为 1 时等待业务配置和提交，屏幕先保留原画面。 */
static void ui_load_page(struct ui_state *ui, const struct display_page *page, int prepared)
{
#if AD1X_DISPLAY_TOUCH
    ui_touch_cancel(ui);
#endif
    const struct display_widget *widgets = ad1x_display_widgets(page);
    ui->fps_enabled = 0;
    for (unsigned i = 0; i < page->widget_count; ++i) {
        widget_state[i].value = widgets[i].initial;
        widget_state[i].x = widgets[i].x;
        widget_state[i].y = widgets[i].y;
        widget_state[i].hidden = widgets[i].initial_hidden;
        if (widgets[i].value_source == DISPLAY_VALUE_FPS) {
            ui->fps_enabled = 1;
        }
    }
    ui->page = page;
    ui->frame = 0;
    ui->prepared = prepared;
    ui->range_active = 0;
    ui->widget_playing = 0;
    ui->widget_first_frame = 0;
    ui->widget_dirty = 0;
    ui->main_page.number = 0;
    /* 有后继页的单帧 once 页也要走一次定时调度，才能自动切到后继页。 */
    ui->playing = !prepared && page->play_mode != DISPLAY_PLAY_HOLD &&
                  (page->frame_count > 1 || (page->play_mode == DISPLAY_PLAY_ONCE && page->next_page));
    ui_reset_clock(ui);
    ui->fps_window_start = ui->last_tick;
    ui->fps_frames = 0;
}

/*
 * 写入当前页指定下标的控件值。返回 1 表示可见内容发生变化，需要重画。
 * 隐藏时也保存新值，下次显示时直接使用最新值。
 */
static int ui_set_widget_value(unsigned index, unsigned value)
{
    if (widget_state[index].value == value) {
        return 0;
    }
    widget_state[index].value = value;
    return !widget_state[index].hidden;
}

/* 将数字限制到导出时设置的范围，再写入运行时控件状态。 */
static int ui_set_number(unsigned index, const struct display_widget *widget, unsigned value)
{
    if (value < widget->minimum) {
        value = widget->minimum;
    }
    if (value > widget->maximum) {
        value = widget->maximum;
    }
    return ui_set_widget_value(index, value);
}

/*
 * 用当前页最近约一秒内成功刷出的帧数，更新绑定 FPS 的数字控件。
 * 返回 1 表示至少一个可见 FPS 控件的显示值发生了变化。
 */
static int ui_update_fps(struct ui_state *ui)
{
    uint32_t elapsed = ui->last_tick - ui->fps_window_start;
    if (!ui->fps_enabled || elapsed < UI_TICKS_PER_SECOND) {
        return 0;
    }
    unsigned fps = (ui->fps_frames * UI_TICKS_PER_SECOND + elapsed / 2u) / elapsed;
    ui->fps_window_start = ui->last_tick;
    ui->fps_frames = 0;

    int redraw = 0;
    const struct display_widget *widgets = ad1x_display_widgets(ui->page);
    for (unsigned i = 0; i < ui->page->widget_count; ++i) {
        if (widgets[i].value_source == DISPLAY_VALUE_FPS) {
            redraw |= ui_set_number(i, &widgets[i], fps);
        }
    }
    return redraw;
}

/* 查找当前页控件。返回页内下标，找不到时返回 -1。 */
static int ui_find_widget(const struct display_page *page, uint32_t id)
{
    const struct display_widget *widgets = ad1x_display_widgets(page);
    for (unsigned i = 0; i < page->widget_count; ++i) {
        if (widgets[i].id == id) {
            return i;
        }
    }
    return -1;
}

/* 主界面业务更新。首帧置为 1，随后每秒向当前方向走一步。 */
static int ui_update_main_page(struct ui_state *ui)
{
#ifdef UI_NUMBER_BACKGROUND_PIC_NUMBER_1
    if (ui->page->id != DISPLAY_PAGE_MAIN) {
        return 0;
    }

    struct ui_main_page_state *page = &ui->main_page;
    uint32_t now = display_port_ticks();
    if (page->number && now - page->last_update_tick < UI_TICKS_PER_SECOND) {
        return 0;
    }

    int index = ui_find_widget(ui->page, UI_NUMBER_BACKGROUND_PIC_NUMBER_1);
    if (index < 0) {
        return 0;
    }
    const struct display_widget *widget = &ad1x_display_widgets(ui->page)[index];
    if (widget->type != DISPLAY_WIDGET_NUMBER || widget->value_source != DISPLAY_VALUE_MANUAL) {
        return 0;
    }

    if (page->number == 0) {
        page->number = 1;
        page->step = 1;
    } else {
        page->number += page->step;
        if (page->number == 100 || page->number == 1) {
            page->step = -page->step;
        }
    }
    page->last_update_tick = now;
    return ui_set_number(index, widget, page->number);
#else
    (void)ui;
    return 0;
#endif
}

/* 调整左上角，保持资源尺寸。允许的坐标要让整个控件留在屏幕内。 */
static int ui_set_widget_pos(unsigned index, const struct display_widget *widget, unsigned x, unsigned y)
{
    unsigned width = widget->width;
    if (widget->type == DISPLAY_WIDGET_NUMBER) {
        width *= widget->digits;
    }
    struct display_widget_state *state = &widget_state[index];
    if (x >= DISPLAY_WIDTH || width > DISPLAY_WIDTH - x ||
        y >= DISPLAY_HEIGHT || widget->height > DISPLAY_HEIGHT - y ||
        (state->x == x && state->y == y)) {
        return 0;
    }
    state->x = x;
    state->y = y;
    return !state->hidden;
}

/* 配置图片控件的单次播放区间。首帧与页面提交或下一次整帧刷新一起显示。 */
static enum ui_draw_request ui_set_widget_range(struct ui_state *ui, unsigned index,
                                                unsigned first, unsigned last)
{
    int was_playing = ui->playing || ui->widget_playing;
    widget_state[index].value = first;
    widget_last_frame[index] = last;
    ui->widget_playing |= 1u << index;
    ui->widget_first_frame |= 1u << index;
    ui->widget_dirty |= !widget_state[index].hidden;
    if (!ui->prepared && !was_playing) {
        ui_reset_clock(ui);
        return UI_DRAW_FIRST;
    }
    return UI_DRAW_NONE;
}

/* 按当前页的控件 ID 更新状态，播放中把更新合并到下一个正常刷新帧。 */
static enum ui_draw_request ui_update_widget(struct ui_state *ui, const int *msg)
{
    int index = ui_find_widget(ui->page, (uint32_t)msg[1]);
    if (index < 0 || msg[2] == INT_MIN) {
        return UI_DRAW_NONE;
    }

    const struct display_widget *widget = &ad1x_display_widgets(ui->page)[index];
    struct display_widget_state *state = &widget_state[index];
    unsigned value = (unsigned)msg[2];
    switch (msg[0]) {
    case MSG_UI_SET_VISIBLE:
        if (value <= 1 && state->hidden != !value) {
            state->hidden = !value;
            ui->widget_dirty = 1;
        }
        break;
    case MSG_UI_SET_NUMBER:
        if (widget->type == DISPLAY_WIDGET_NUMBER && widget->value_source == DISPLAY_VALUE_MANUAL) {
            ui->widget_dirty |= ui_set_number(index, widget, msg[2] < 0 ? 0u : value);
        }
        break;
    case MSG_UI_SET_WIDGET_FRAME:
        if ((widget->type == DISPLAY_WIDGET_IMAGE || ad1x_display_is_stream_widget(widget)) &&
            value < widget->image_count) {
            ui->widget_playing &= ~(1u << index);
            ui->widget_first_frame &= ~(1u << index);
            ui->widget_dirty |= ui_set_widget_value(index, value);
        }
        break;
    case MSG_UI_SET_WIDGET_POS:
        ui->widget_dirty |= ui_set_widget_pos(index, widget, value, (unsigned)msg[3]);
        break;
    case MSG_UI_SET_WIDGET_RANGE:
        if ((widget->type == DISPLAY_WIDGET_IMAGE || ad1x_display_is_stream_widget(widget)) &&
            value <= (unsigned)msg[3] &&
            (unsigned)msg[3] < widget->image_count) {
            return ui_set_widget_range(ui, index, value, (unsigned)msg[3]);
        }
        break;
    }
    return UI_DRAW_NONE;
}

/* 推进一帧背景。导出的单次播放按照页面配置接续，指定区间留在尾帧。 */
static int ui_advance_background(struct ui_state *ui)
{
    if (ui->range_active) {
        if (ui->frame < ui->last_frame) {
            ++ui->frame;
        }
        return 1;
    }
    if (ui->frame + 1 < ui->page->frame_count) {
        ++ui->frame;
        return 1;
    }
    if (ui->page->play_mode != DISPLAY_PLAY_ONCE) {
        ui->frame = 0;
        return 1;
    }
    const struct display_page *next = ad1x_display_find_page(ui->page->next_page);
    if (next) {
        ui_load_page(ui, next, 0);
        return 1;
    }
    ui->playing = 0;
    return 0;
}

/* 背景和图片控件共享现有 tick 与帧率节拍，每个到期时刻最多提交一帧。 */
static int ui_should_draw(struct ui_state *ui, int redraw)
{
    uint32_t now = display_port_ticks();
    uint32_t elapsed = now - ui->last_tick;
    ui->last_tick = now;
    if (!ui->playing && !ui->widget_playing) {
        return redraw;
    }
    /* 来不及处理的帧时刻合并为一次，避免慢帧结束后连续补刷。 */
    ui->phase += elapsed * AD1X_DISPLAY_FPS;
    if (ui->phase < UI_TICKS_PER_SECOND) {
        return redraw;
    }
    ui->phase %= UI_TICKS_PER_SECOND;
    if (ui->playing) {
        redraw |= ui_advance_background(ui);
    }
    uint32_t ready = ui->widget_playing & ~ui->widget_first_frame;
    for (unsigned i = 0; ready; ++i, ready >>= 1) {
        if (ready & 1u) {
            ++widget_state[i].value;
        }
    }
    return redraw || ui->widget_playing;
}

/* 只在整帧 DMA 成功后结束指定区间，每个尾帧只通知一次。 */
static void ui_finish_animations(struct ui_state *ui)
{
    if (ui->range_active && ui->playing && ui->frame == ui->last_frame) {
        ui->range_active = 0;
        ui->playing = 0;
        ad1x_ui_on_animation_end(ui->page->id, UI_ANIMATION_BACKGROUND);
    }
    if (!ui->widget_playing) {
        return;
    }
    ui->widget_first_frame = 0;
    const struct display_widget *widgets = ad1x_display_widgets(ui->page);
    for (unsigned i = 0, active = ui->widget_playing; active; ++i, active >>= 1) {
        if ((active & 1u) && widget_state[i].value == widget_last_frame[i]) {
            ui->widget_playing &= ~(1u << i);
            ad1x_ui_on_animation_end(ui->page->id, widgets[i].id);
        }
    }
}

/* 解析一条业务消息。准备状态下控件修改保留到首次提交，期间暂停推进和刷屏。 */
static enum ui_draw_request ui_handle_message(struct ui_state *ui, const int *msg)
{
    switch (msg[0]) {
    case MSG_UI_SELECT_PAGE:
    case MSG_UI_SHOW_PAGE: {
        const struct display_page *page = ad1x_display_find_page((uint32_t)msg[1]);
        if (page != NULL) {
            int prepared = msg[0] == MSG_UI_SELECT_PAGE;
            ui_load_page(ui, page, prepared);
            return prepared ? UI_DRAW_NONE : UI_DRAW_FIRST;
        }
        break;
    }
    case MSG_UI_SET_FRAME:
        if ((unsigned)msg[1] < ui->page->frame_count) {
            ui->frame = (unsigned)msg[1];
            ui->playing = 0;
            ui->range_active = 0;
            return UI_DRAW_NOW;
        }
        break;
    case MSG_UI_REFRESH:
    case MSG_UI_DISPLAY_REFRESH:
        if (ui->prepared) {
            ui->prepared = 0;
            ui_reset_clock(ui);
            ui->fps_window_start = ui->last_tick;
            return UI_DRAW_FIRST;
        }
        return UI_DRAW_NOW;
    case MSG_UI_SET_PLAYING:
        if (msg[1] == 0 || msg[1] == 1) {
            ui->playing = msg[1] && (ui->range_active || ui->page->frame_count > 1 ||
                          (ui->page->play_mode == DISPLAY_PLAY_ONCE && ui->page->next_page));
            ui_reset_clock(ui);
        }
        break;
    case MSG_UI_PLAY_RANGE:
        if ((unsigned)msg[1] <= (unsigned)msg[2] && (unsigned)msg[2] < ui->page->frame_count) {
            ui->frame = (unsigned)msg[1];
            ui->last_frame = (unsigned)msg[2];
            ui->range_active = 1;
            ui->playing = 1;
            ui_reset_clock(ui);
            if (ui->prepared) {
                ui->prepared = 0;
                ui->fps_window_start = ui->last_tick;
            }
            return UI_DRAW_FIRST;
        }
        break;
    case MSG_UI_SET_NUMBER:
    case MSG_UI_SET_VISIBLE:
    case MSG_UI_SET_WIDGET_FRAME:
    case MSG_UI_SET_WIDGET_POS:
    case MSG_UI_SET_WIDGET_RANGE:
        return ui_update_widget(ui, msg);
#if AD1X_DISPLAY_TOUCH
    case MSG_UI_TOUCH:
        if (!ui->prepared) {
            ui_handle_touch(ui, msg[1], (unsigned)msg[2], (unsigned)msg[3]);
        }
        break;
#endif
    default:
        break;
    }
    return UI_DRAW_NONE;
}

/* 每轮处理一条消息。SDK 只写入实际收到的参数，先填入缺省值。 */
static enum ui_draw_request ui_poll_message(struct ui_state *ui, int *msg, int capacity)
{
    msg[1] = -1;
    msg[2] = INT_MIN;
    msg[3] = -1;
    if (get_msg(capacity, msg) != MSG_NO_ERROR || msg[0] == NO_MSG) {
        return UI_DRAW_NONE;
    }
    return ui_handle_message(ui, msg);
}

/*
 * 画一帧当前页，包含全屏背景和可见控件。显示驱动等最后一块 DMA 结束后返回。
 * 返回 0 表示成功。开启计时宏后，每 32 帧向串口报告耗时估算。
 */
static int ui_draw_frame(struct ui_state *ui)
{
#if AD1X_DISPLAY_TIMING
    enum { TIMED_FRAMES = 32, TICK_MS = 2 };
    uint32_t start = display_port_ticks_2ms();
#endif
    int err = ad1x_display_draw_page(ui->page, ui->frame, widget_state);
    if (err != 0) {
        return err;
    }
#if AD1X_DISPLAY_TIMING
    uint32_t elapsed = display_port_ticks_2ms() - start;
    if (elapsed > ui->peak_ticks) {
        ui->peak_ticks = elapsed;
    }
    if (++ui->measured_frames == TIMED_FRAMES) {
        if (ui->peak_ticks) {
            /* 取统计窗口里最慢的一帧，再加一个 2 ms tick 作为测量余量。 */
            unsigned frame_ms = (ui->peak_ticks + 1) * TICK_MS;
            display_port_report_timing(frame_ms, 1000u / frame_ms);
        }
        ui->measured_frames = 0;
        ui->peak_ticks = 0;
    }
#endif
    return 0;
}

/* 根据消息和播放节拍刷新。未提交的页面保留在准备状态。 */
static int ui_refresh_if_needed(struct ui_state *ui, enum ui_draw_request request)
{
    if (ui->prepared) {
        return 0;
    }

    /* 首帧直接刷出，从下轮开始按节拍推进。 */
    int draw_content = request == UI_DRAW_FIRST || ui_should_draw(ui, request == UI_DRAW_NOW);
    ui->widget_dirty |= ui_update_main_page(ui);
    int playing = ui->playing || ui->widget_playing;
    if (!playing && ui->widget_dirty) {
        draw_content = 1;
    }

    int fps_changed = ui_update_fps(ui);
    int draw_fps_only = !playing && fps_changed;
    if (!draw_content && !draw_fps_only) {
        return 0;
    }

    int err = ui_draw_frame(ui);
    if (err != 0) {
        return err;
    }

    /* 静止时只为显示 FPS 而刷的一帧不计入统计。 */
    if (draw_content && ui->fps_enabled) {
        ++ui->fps_frames;
    }
    ui->widget_dirty = 0;
    ui_finish_animations(ui);
    return 0;
}

/*
 * voice_toy 显示模式入口。初始化并画出首帧后，循环处理一条消息、推进
 * 播放节拍，再按需刷新。业务通过 SDK 消息队列与这里交互。
 * 初始化或传输出错时关背光并报错，留在故障循环。
 */
void toy_ui_app(void)
{
    /* 按消息头能编码的最大参数数分配缓存，保证每次取走一条完整消息。 */
    int msg[1 << MSG_PARAM_BIT_LEN];
    struct ui_state ui = {0};

    /* 优先使用开机页。首帧成功画完后再点亮背光。 */
    const struct display_page *page = ad1x_display_start_page();
    if (page == NULL || ad1x_display_init() != 0) {
        goto __toy_ui_error;
    }
    ui_load_page(&ui, page, 0);
    ui_update_main_page(&ui);
    if (ad1x_display_draw_page(ui.page, ui.frame, widget_state) != 0) {
        goto __toy_ui_error;
    }
    display_port_backlight(1);
    ui.last_tick = display_port_ticks();
    if (ui.fps_enabled) {
        ui.fps_frames = 1;
    }

    while (1) {
        display_port_watchdog();
        enum ui_draw_request request = ui_poll_message(&ui, msg, sizeof(msg) / sizeof(msg[0]));
        if (ui_refresh_if_needed(&ui, request) != 0) {
            break;
        }
    }

__toy_ui_error:
    display_port_backlight(0);
    display_port_error("GC9307 panel or picture transfer failed");
    for (;;) {
        display_port_watchdog();
    }
}
#endif
