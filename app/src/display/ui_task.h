#ifndef AD1X_UI_TASK_H
#define AD1X_UI_TASK_H

#include <stdint.h>
#include "display_config.h"

/*
 * voice_toy 显示模式入口，持续处理页面、控件和刷新。
 * 业务通过 post_msg 发送 msg.h 定义的 UI 消息，由本任务统一执行。
 */
void toy_ui_app(void);

#define UI_ANIMATION_BACKGROUND 0u

/*
 * 可由业务覆盖。指定区间的尾帧推屏成功后，在 UI 任务内回调一次。
 * target_id 为图片控件 ID，UI_ANIMATION_BACKGROUND 表示全屏背景。
 * 默认保留尾帧。可用 post_msg 提交下一步操作，回调中不要等待或直接刷屏。
 */
void ad1x_ui_on_animation_end(uint32_t page_id, uint32_t target_id);

enum ui_touch_event {
    UI_TOUCH_DOWN = 1,
    UI_TOUCH_MOVE,
    UI_TOUCH_UP,
    UI_TOUCH_CANCEL,
    UI_TOUCH_CLICK, /* Sent by the UI after UP. */
};

#if AD1X_DISPLAY_TOUCH
/*
 * 可由业务覆盖的触摸回调，在 UI 任务内执行。action 为控件的动作 ID，
 * 0 表示无有效动作。业务可在回调中用 post_msg 请求切页或更新控件。
 */
void ad1x_ui_on_touch(uint32_t page_id, enum ui_touch_event event,
                      unsigned x, unsigned y, uint16_t action);
#endif

#endif
