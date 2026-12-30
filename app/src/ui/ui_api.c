#include "ui_api.h"
#include "msg.h"
#include "mic.h"
#include "charge.h"
#include "core/ui_core.h"
#include "core/ui_anim.h"
#include "core/ui_ll.h"
#include "all_image_id.h"
#include "vm_api.h"
#include "atomization.h"
#include "atomize_app.h"
#include "jiffies.h"


#undef _DEBUG_H_
#define LOG_TAG_CONST       UI_API          //修改成文件名
#define LOG_TAG             "[UI_API]"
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

#if UI_API_TRACE_ENABLE
static struct {
    u32 last_report;
    u32 seen;
    u8 count;
    const char *flow[TRACE_FUNCTIONS];
} ui_trace;

/* 记录本轮调用过的 UI 接口，同一个接口只记第一次。 */
void ui_api_trace_call(enum ui_trace_function function, const char *name)
{
    const unsigned bit = 1u << function;
    if ((ui_trace.seen & bit) != 0) {
        return;
    }
    if (ui_trace.count == 0) {
        UI_LOG_INFO(" %s: first=%s\r\n", __func__, name);
    }
    ui_trace.seen |= bit;
    ui_trace.flow[ui_trace.count++] = name;
}

/* 每秒最多输出一次当前页、帧号和接口调用顺序，便于排查页面流程。 */
void ui_api_trace_poll(void)
{
    const u32 now = jiffies;
    if (ui_trace.count == 0 || now - ui_trace.last_report < HZ) {
        return;
    }
    ui_trace.last_report = now;

    const ui_page_t *page = ui_get_disp_drv()->disp_page;
    const ImageInfo_t *picture = page ? page->pic : NULL;
    unsigned resource_id = 0;
    unsigned frame_count = 0;
    if (picture != NULL) {
        resource_id = picture->id;
        frame_count = picture->number;
    }

    UI_LOG_INFO(" %s: tick=%u page=%u\r\n",
                __func__, (unsigned)now, (unsigned)ui_main_var.cur_ui_page);
    UI_LOG_INFO("   slot=0x%08x next_frame=%u/%u\r\n",
                resource_id, (unsigned)ui_main_var.ui_pic_index, frame_count);
    for (unsigned i = 0; i < ui_trace.count; ++i) {
        UI_LOG_INFO("   %u. %s\r\n", i + 1, ui_trace.flow[i]);
    }
    ui_trace.seen = 0;
    ui_trace.count = 0;
}

#endif

page_manage_t page_manage;

/* 旧版文字控件直接引用这两个缓冲区，所以它们在整个运行期间有效。 */
static char main_battery_text[4] = "  1";
static char main_oil_text[4] = "  1";
static char boot_battery_text[4] = "  1";
static char boot_oil_text[4] = "  1";

/* 旧布局缺少电量或油量数字控件时，使用对应图片的位置补上文字。 */
void ui_page_add_numbers(ui_page_t **page)
{
    UI_API_TRACE(TRACE_ADD_NUMBERS);
    /* 编辑器导入的页面直接使用导出布局。 */
    if (ui_page_uses_editor_layout(*page)) {
        return;
    }
    char *battery_text = main_battery_text;
    char *oil_text = main_oil_text;
    if (page == &page_manage_array[PAGE_POWERON]) {
        battery_text = boot_battery_text;
        oil_text = boot_oil_text;
    }
    if (!ui_numbers_has_binding(*page, UI_NUMBER_BINDING_BATTERY)) {
        ui_text_add_by_id(page, BAT_PERCENT_PIC1, battery_text, 13, COLOR_W);
    }
    if (!ui_numbers_has_binding(*page, UI_NUMBER_BINDING_OIL)) {
        ui_text_add_by_id(page, OIL_PERCENT_PIC1, oil_text, 13, COLOR_W);
    }
}

/* 把百分数转成三格右对齐的文字，空位补空格，最后一字节结束字符串。 */
static void ui_format_percent(char text[4], u8 value)
{
    UI_API_TRACE(TRACE_FORMAT_PERCENT);
    if (value >= 100) {
        memcpy(text, "100", 4);
        return;
    }
    text[0] = ' ';
    text[1] = ' ';
    if (value >= 10) {
        text[1] = '0' + value / 10;
    }
    text[2] = '0' + value % 10;
    text[3] = '\0';
}

/* 只更新主页上的电量和油量数字。位置由主页布局决定。 */
void ui_page_main_number(u8 bat_percent, u8 oil_percent)
{
    UI_API_TRACE(TRACE_MAIN_NUMBER);
    ui_page_t *page = page_manage_array[PAGE_MAIN];
    ui_format_percent(main_battery_text, bat_percent);
    ui_format_percent(main_oil_text, oil_percent);
    ui_numbers_set_binding(page, UI_NUMBER_BINDING_BATTERY, bat_percent);
    ui_numbers_set_binding(page, UI_NUMBER_BINDING_OIL, oil_percent);
}

/* 每秒取一次演示百分数，从 1 增至 100，再减回 1。 */
static bool ui_read_demo_percent(u8 *percent)
{
    UI_API_TRACE(TRACE_READ_DEMO_PERCENT);
    enum { LEVEL_MAX = 100, LEVEL_CYCLE = 2 * (LEVEL_MAX - 1) };
    static u32 last_tick;
    static u8 phase;
    static bool started;
    const u32 now = jiffies;
    if (!started) {
        last_tick = now;
        started = true;
        return false;
    }

    const u32 elapsed = now - last_tick;
    if (elapsed < HZ) {
        return false;
    }

    const u32 seconds = elapsed / HZ;
    last_tick += seconds * HZ;
    phase = (phase + seconds) % LEVEL_CYCLE;

    if (phase < LEVEL_MAX) {
        *percent = phase + 1;
    } else {
        *percent = LEVEL_CYCLE + 1 - phase;
    }
    return true;
}

/* 给指定页面的电量和油量控件写入演示值，供普通页面和旧动画入口使用。 */
static void ui_page_demo_numbers(ui_page_t *page)
{
    UI_API_TRACE(TRACE_PAGE_DEMO_NUMBERS);
    if (page == NULL) {
        return;
    }
    u8 demo_percent;
    if (!ui_read_demo_percent(&demo_percent)) {
        return;
    }
    if (page == page_manage_array[PAGE_MAIN]) {
        ui_page_main_number(demo_percent, demo_percent);
        return;
    }
    if (page == page_manage_array[PAGE_POWERON]) {
        ui_format_percent(boot_battery_text, demo_percent);
        ui_format_percent(boot_oil_text, demo_percent);
    }
    ui_numbers_set_binding(page, UI_NUMBER_BINDING_BATTERY, demo_percent);
    ui_numbers_set_binding(page, UI_NUMBER_BINDING_OIL, demo_percent);
}

/* 旧动画入口只更新驱动当前显示的页面。 */
void ui_page_update_numbers(void)
{
    UI_API_TRACE(TRACE_UPDATE_NUMBERS);
    ui_page_demo_numbers(ui_get_disp_drv()->disp_page);
}

/* 用编辑器导出的页面资源 ID 打开自定义页面，立即画首帧并开始循环刷新。 */
bool ui_show_resource_page(img_id_t resource_id)
{
    UI_API_TRACE(TRACE_SHOW_RESOURCE);
    UI_LOG_INFO(" %s: resource=0x%08x\r\n", __func__, (unsigned)resource_id);
    ui_page_t *page = NULL;
    if (!ui_project_load_page(&page, resource_id)) {
        UI_LOG_ERROR(" %s: cannot load resource=0x%08x\r\n", __func__, (unsigned)resource_id);
        return false;
    }

    /* 新页准备成功后，再替换 PAGE_ANIM 中的旧页面。 */
    ui_page_t *previous = page_manage_array[PAGE_ANIM];
    page_manage_array[PAGE_ANIM] = page;
    ui_set_disp_page(page);
    freeList(&previous);
    ui_status_clear();
    ui_main_var.cur_ui_page = PAGE_ANIM;
    ui_main_var.ui_period = UI_ANIM_REFRESH_PERIOD;
    ui_page_custom();
    return true;
}

/* 刷新主页的数字和背景，播到最后一帧后从头循环。 */
void ui_page_main(void)
{
    UI_API_TRACE(TRACE_MAIN);
    ui_page_t *page = page_manage_array[PAGE_MAIN];
    if (page == NULL) {
        return;
    }
    if (page->pic == NULL) {
        return;
    }

    /* 1. 选主页背景动画帧。播到最后一帧后，下一次从头播放。 */
    img_id_t background_id = 0;
#ifdef UI_MAIN_IMAGE_01
    background_id = UI_MAIN_IMAGE_01;  /* 背景动画图 */
#endif
    u16 frame_count = ui_obj_img_get_number(page, background_id);
    if (frame_count <= 1) {
        background_id = ui_page_playback_id(page, page->pic->id);
        frame_count = ui_obj_img_get_number(page, background_id);
    }
    if (frame_count == 0) {
        return;
    }
    u16 loop_start = 1;
#if AD1X_J444_TEST_MODE && AD1X_DISPLAY_USE_JPEG && AD1X_DISPLAY_JPEG_444 && AD1X_DISPLAY_JPEG_QUALITY == 55
    /* A/B 都循环主页序号 0～31。短动画保持原逻辑。 */
    if (frame_count >= 32) {
        frame_count = 32;
        loop_start = 0;
        if (ui_main_var.ui_pic_index >= frame_count) {
            ui_main_var.ui_pic_index = loop_start;
        }
    }
#endif
    ui_obj_img_set_src(page, background_id, ui_main_var.ui_pic_index);
    ui_main_var.ui_pic_index++;
    if (ui_main_var.ui_pic_index >= frame_count) {
        ui_main_var.ui_pic_index = loop_start;
    }

#ifdef UI_MAIN_IMAGE_02
    ui_obj_img_set_src(page, UI_MAIN_IMAGE_02, 1);
#endif
#ifdef UI_MAIN_IMAGE_03
    ui_obj_img_set_src(page, UI_MAIN_IMAGE_03, 1);
#endif
#ifdef UI_MAIN_TEXT_01
    ui_obj_img_set_src(page, UI_MAIN_TEXT_01, 1);
#endif
    /* 2. 更新主页的两个数字。现用演示值，接产品时在这里读取电量和油量。 */
    // u8 demo_percent;
    // if (ui_read_demo_percent(&demo_percent)) {
    //     u8 battery_percent = demo_percent;
    //     u8 oil_percent = demo_percent;
    //     ui_page_main_number(battery_percent, oil_percent);
    // }

    /* 3. 一次刷出主页背景、图标、文字和数字。 */
    ui_refr(ui_get_disp_drv());
}

/* 绘制一帧开机画面，末帧显示成功后发送下一步的消息。 */
void ui_page_power_on(void)
{
    UI_API_TRACE(TRACE_POWER_ON);
    ui_page_t *page = page_manage_array[PAGE_POWERON];
    if (page == NULL) {
        return;
    }
    if (page->pic == NULL) {
        return;
    }

    /* 选择“开机动画图”。没有多帧控件时，播放开机页的默认资源。 */
    img_id_t background_id = 0;
#ifdef UI_POWER_ON_IMAGE_01
    background_id = UI_POWER_ON_IMAGE_01;
#endif
    u16 frame_count = ui_obj_img_get_number(page, background_id);
    if (frame_count <= 1) {
        background_id = ui_page_playback_id(page, page->pic->id);
        frame_count = ui_obj_img_get_number(page, background_id);
    }
    if (frame_count == 0) {
        return;
    }
    ui_obj_img_set_src(page, background_id, ui_main_var.ui_pic_index);
    ui_main_var.ui_pic_index++;
    bool animation_finished = false;
    if (ui_main_var.ui_pic_index >= frame_count) {
        /* 如果业务留在开机页，下一次刷新就从第 0 帧开始。 */
        ui_main_var.ui_pic_index = 0;
        animation_finished = true;
    }
#ifdef UI_POWER_ON_TEXT_01
    /* 开机文字有第二帧时显示它，单帧文字沿用编辑器设置。 */
    if (ui_obj_img_get_number(page, UI_POWER_ON_TEXT_01) > 1) {
        ui_obj_img_set_src(page, UI_POWER_ON_TEXT_01, 1);
    }
#endif

    /* 刷出开机动画和编辑器配置的固定控件。 */
    ui_refr(ui_get_disp_drv());

    /* 末帧刷出后，才发送下一步的消息。 */
    if (!animation_finished) {
        return;
    }
    if (ui_legacy_display_failed()) {
        return;
    }
    /* 开机动画播完后做什么，由这里发出的消息决定。
     * 当前发送 MSG_UI_MAIN 切换到主页。要执行其他动作，就在这里换消息。
     * 如果要继续循环播放开机动画，可以不发送切页消息。
     */
    if (post_msg(1, MSG_UI_MAIN) != MSG_NO_ERROR) {
        UI_LOG_ERROR(" %s: cannot post MSG_UI_MAIN\r\n", __func__);
    }
}

/* 显示关机页的一帧背景和控件。多帧背景从头循环。 */
void ui_page_power_off(void)
{
    UI_API_TRACE(TRACE_POWER_OFF);
    ui_page_t *page = page_manage_array[PAGE_POWEROFF];
    if (page == NULL) {
        return;
    }
    if (page->pic == NULL) {
        return;
    }

    /* 选择关机页的当前帧，并保存下一帧号。 */
    img_id_t background_id = ui_page_playback_id(page, page->pic->id);
    u16 frame_count = ui_obj_img_get_number(page, background_id);
    if (frame_count == 0) {
        return;
    }
    u16 frame = ui_main_var.ui_pic_index % frame_count;
    ui_obj_img_set_src(page, background_id, frame);
    frame++;
    if (frame >= frame_count) {
        frame = 0;
    }
    ui_main_var.ui_pic_index = frame;

    /* 如果本页配置了电量或油量数字，就更新本页数字，再刷出关机画面。 */
    ui_page_demo_numbers(page);
    ui_refr(ui_get_disp_drv());
}

/* 显示警告页的一帧背景和控件。多帧背景从头循环。 */
void ui_page_warning(void)
{
    UI_API_TRACE(TRACE_WARNING);
    ui_page_t *page = page_manage_array[PAGE_WARNING];
    if (page == NULL) {
        return;
    }
    if (page->pic == NULL) {
        return;
    }

    /* 选择警告页的当前帧，并保存下一帧号。 */
    img_id_t background_id = ui_page_playback_id(page, page->pic->id);
    u16 frame_count = ui_obj_img_get_number(page, background_id);
    if (frame_count == 0) {
        return;
    }
    u16 frame = ui_main_var.ui_pic_index % frame_count;
    ui_obj_img_set_src(page, background_id, frame);
    frame++;
    if (frame >= frame_count) {
        frame = 0;
    }
    ui_main_var.ui_pic_index = frame;

    /* 如果本页配置了电量或油量数字，就更新本页数字，再刷出警告画面。 */
    ui_page_demo_numbers(page);
    ui_refr(ui_get_disp_drv());
}

/* 显示Turbo 页的一帧背景和控件。多帧背景从头循环。 */
void ui_page_turbo(void)
{
    UI_API_TRACE(TRACE_TURBO);
    ui_page_t *page = page_manage_array[PAGE_TURBO];
    if (page == NULL) {
        return;
    }
    if (page->pic == NULL) {
        return;
    }

    /* 选择Turbo 页的当前帧，并保存下一帧号。 */
    img_id_t background_id = ui_page_playback_id(page, page->pic->id);
    u16 frame_count = ui_obj_img_get_number(page, background_id);
    if (frame_count == 0) {
        return;
    }
    u16 frame = ui_main_var.ui_pic_index % frame_count;
    ui_obj_img_set_src(page, background_id, frame);
    frame++;
    if (frame >= frame_count) {
        frame = 0;
    }
    ui_main_var.ui_pic_index = frame;

    /* 如果本页配置了电量或油量数字，就更新本页数字，再刷出Turbo 画面。 */
    ui_page_demo_numbers(page);
    ui_refr(ui_get_disp_drv());
}

/* 显示自定义页的一帧背景和控件。多帧背景从头循环。 */
void ui_page_custom(void)
{
    UI_API_TRACE(TRACE_CUSTOM);
    ui_page_t *page = page_manage_array[PAGE_ANIM];
    if (page == NULL) {
        return;
    }
    if (page->pic == NULL) {
        return;
    }

    /* 选择自定义页的当前帧，并保存下一帧号。 */
    img_id_t background_id = ui_page_playback_id(page, page->pic->id);
    u16 frame_count = ui_obj_img_get_number(page, background_id);
    if (frame_count == 0) {
        return;
    }
    u16 frame = ui_main_var.ui_pic_index % frame_count;
    ui_obj_img_set_src(page, background_id, frame);
    frame++;
    if (frame >= frame_count) {
        frame = 0;
    }
    ui_main_var.ui_pic_index = frame;

    /* 如果本页配置了电量或油量数字，就更新本页数字，再刷出自定义画面。 */
    ui_page_demo_numbers(page);
    ui_refr(ui_get_disp_drv());
}

/* 按当前模式选择普通或 Turbo 背景，隐藏另一张背景后刷新。 */
void ui_page_atomizing(void)
{
    UI_API_TRACE(TRACE_ATOMIZING);
    ui_page_t *page = page_manage_array[PAGE_PUFF_MOMENT];
    if (page == NULL) {
        return;
    }
    if (page->pic == NULL) {
        return;
    }

    /* 先按业务模式选普通背景或 Turbo 背景。 */
    img_id_t visible_background = PUFF_MOMENT_PIC;
    img_id_t hidden_background = TURBO_ON_PIC;
    if (atomizer_var.trube_flag) {
        visible_background = TURBO_ON_PIC;
        hidden_background = PUFF_MOMENT_PIC;
    }

    u16 frame_count = ui_obj_img_get_number(page, visible_background);
    bool use_default_background = false;
    if (frame_count == 0) {
        /* 当前模式没有素材时，使用吸烟页导入的默认背景。 */
        use_default_background = true;
        visible_background = ui_page_playback_id(page, page->pic->id);
        frame_count = ui_obj_img_get_number(page, visible_background);
    } else {
        ui_set_img_hidden(page, hidden_background, true);
    }
    if (frame_count == 0) {
        return;
    }

    /* 模式切换后帧数可能改变，先换算成本页有效帧号。 */
    u16 frame = ui_main_var.ui_pic_index % frame_count;
    ui_obj_img_set_src(page, visible_background, frame);
    frame++;
    if (frame >= frame_count) {
        frame = 0;
    }
    ui_main_var.ui_pic_index = frame;

    if (use_default_background) {
        ui_page_demo_numbers(page);
    }
    /* 一次刷出吸烟背景和所属控件。 */
    ui_refr(ui_get_disp_drv());
}


/* 先播充电入场动画，之后按当前电量选取两帧交替显示。 */
void ui_page_charge(void)
{
    UI_API_TRACE(TRACE_CHARGE);
    ui_page_t *page = page_manage_array[PAGE_CHARGE];
    if (page == NULL) {
        return;
    }

    /* 开头 26 帧是入场动画，之后每档电量用两张图交替显示。 */
    enum { CHARGE_INTRO_FRAMES = 26, CHARGE_FRAMES_PER_LEVEL = 2 };
    static u8 blink_step;
    static u16 intro_frame;
    u16 frame;

    if (intro_frame < CHARGE_INTRO_FRAMES) {
        frame = intro_frame;
        intro_frame++;
    } else {
        blink_step++;
        u32 battery_percent = get_battery_percent_for_disp();
        u32 level_offset = battery_percent * CHARGE_FRAMES_PER_LEVEL;
        u8 blink_offset = 1 + blink_step % CHARGE_FRAMES_PER_LEVEL;
        frame = CHARGE_INTRO_FRAMES + level_offset + blink_offset;
    }

    /* 选定充电背景帧，再把充电页和控件一起刷出。 */
    ui_obj_img_set_src(page, CHARGE_PIC, frame);
    ui_refr(ui_get_disp_drv());
}


