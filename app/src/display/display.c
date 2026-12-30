#include "ui_lib.h"
#if AD1X_DISPLAY_ONLY

#include "display.h"
#include "display_port.h"
#include "gc9307.h"
#include <string.h>

struct display_picture {
    uint32_t offset;
    uint32_t size;
};

struct display_widget_image {
    uint32_t rgb_offset;
    uint32_t alpha_offset;
};

#define AD1X_DEFINE_PICTURE_INDEX
#include "all_image_id.h"

enum {
    STRIP_COUNT = DISPLAY_HEIGHT / DISPLAY_STRIP_ROWS,
    PICTURE_COUNT = sizeof(display_pictures) / sizeof(display_pictures[0]),
};
extern const uint8_t ad1x_picture_data[DISPLAY_ASSET_SIZE];
extern const uint8_t ad1x_picture_data_end[];
extern const uint8_t ad1x_widget_data[];
extern const uint8_t ad1x_widget_data_end[];
/* JPEG decodes straight into alternating LCD DMA buffers. */
#if DISPLAY_ASSET_CODEC == DISPLAY_CODEC_JPEG
static uint16_t line_buffer[2][UI_JPEG_LCD_PIXELS] __attribute__((aligned(4)));
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
static int footer_on_screen;
_Static_assert(DISPLAY_ASSET_STATIC_FOOTER_Y > 0 && DISPLAY_ASSET_STATIC_FOOTER_Y < DISPLAY_HEIGHT,
               "Invalid static footer position");
_Static_assert(DISPLAY_ASSET_STATIC_FOOTER_OFFSET +
               (DISPLAY_HEIGHT - DISPLAY_ASSET_STATIC_FOOTER_Y) * DISPLAY_ROW_BYTES <=
               DISPLAY_WIDGET_ASSET_SIZE, "Static footer exceeds widget data");
#endif
#else
/* Predictive strip codecs also keep a previous row. */
enum {
    DISPLAY_BUFFER_BYTES = 2 * DISPLAY_STRIP_BYTES +
                           ((DISPLAY_ASSET_CODEC == DISPLAY_CODEC_DEFLATE ||
                             DISPLAY_ASSET_CODEC == DISPLAY_CODEC_PREDICT565) ? DISPLAY_ROW_BYTES : 0),
};
static uint8_t line_buffer[DISPLAY_BUFFER_BYTES] __attribute__((aligned(4)));
#endif

#if DISPLAY_ASSET_CODEC != DISPLAY_CODEC_JPEG
static int decoder_begin(const uint8_t *source, size_t size)
{
#if DISPLAY_ASSET_CODEC == DISPLAY_CODEC_HUFF565 || DISPLAY_ASSET_CODEC == DISPLAY_CODEC_PREDICT565
    return ui_huff565_begin(source, size);
#elif DISPLAY_ASSET_CODEC == DISPLAY_CODEC_FAST565
    return ui_fast565_begin(source, size);
#elif DISPLAY_ASSET_CODEC == DISPLAY_CODEC_WEBP
    return ui_webp_begin(source, size);
#elif AD1X_DISPLAY_USE_INDEXED
    return ui_indexed_begin(source, size);
#else
    return ui_deflate_begin(source, size);
#endif
}

static int decoder_strip(uint8_t *out, unsigned strip)
{
    int last = strip + 1 == STRIP_COUNT;
#if DISPLAY_ASSET_CODEC == DISPLAY_CODEC_HUFF565
    return ui_huff565_strip(out, DISPLAY_STRIP_BYTES, last);
#elif DISPLAY_ASSET_CODEC == DISPLAY_CODEC_PREDICT565
    int status = ui_huff565_strip(out, DISPLAY_STRIP_BYTES, last);
    if (status == 0) {
        ui_predict565_restore(out, line_buffer + 2 * DISPLAY_STRIP_BYTES, strip == 0);
    }
    return status;
#elif DISPLAY_ASSET_CODEC == DISPLAY_CODEC_FAST565
    return ui_fast565_strip(out, DISPLAY_STRIP_BYTES, last);
#elif DISPLAY_ASSET_CODEC == DISPLAY_CODEC_WEBP
    return ui_webp_strip(out, last);
#elif AD1X_DISPLAY_USE_INDEXED
    return ui_indexed_strip(out, last);
#else
    uint8_t *previous_row = line_buffer + 2 * DISPLAY_STRIP_BYTES;
    return ui_deflate_rows(out, previous_row, DISPLAY_ROW_BYTES, DISPLAY_STRIP_ROWS, strip == 0, last);
#endif
}

#endif /* non-JPEG strip decoders */

#if defined(DISPLAY_ASSET_JPEG_444) && AD1X_J444_FAST_OVERLAY
#define J444_FAST_COMPOSE 1
#else
#define J444_FAST_COMPOSE 0
#endif

/*
 * UI 启动时调用。先核对链接进固件的背景和控件资源长度，再初始化显示端口
 * 和 LCD。返回 0 表示初始化成功，此后可以推送首帧。
 */
int ad1x_display_init(void)
{
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
    footer_on_screen = 0;
#endif
    if ((uintptr_t)ad1x_picture_data_end - (uintptr_t)ad1x_picture_data != DISPLAY_ASSET_SIZE ||
        (uintptr_t)ad1x_widget_data_end - (uintptr_t)ad1x_widget_data != DISPLAY_WIDGET_ASSET_SIZE) {
        return -1;
    }
    return display_port_open() == 0 ? gc9307_init() : -1;
}

/* RGB565 resources already have the LCD byte order. Keep all reads inside
 * the clipped rectangle, including odd-width or unaligned widget edges. */
typedef uint32_t display_word_t __attribute__((may_alias));
static void copy_rgb565_row(uint8_t *out, const uint8_t *src, unsigned pixels)
{
    if ((((uintptr_t)out | (uintptr_t)src) & 3u) == 0) {
        display_word_t *dst = (display_word_t *)out;
        const volatile display_word_t *in = (const volatile display_word_t *)src;
        while (pixels >= 8) {
            dst[0] = in[0];
            dst[1] = in[1];
            dst[2] = in[2];
            dst[3] = in[3];
            dst += 4;
            in += 4;
            pixels -= 8;
        }
        while (pixels >= 2) {
            *dst++ = *in++;
            pixels -= 2;
        }
        if (pixels) {
            out = (uint8_t *)dst;
            src = (const uint8_t *)in;
            out[0] = src[0];
            out[1] = src[1];
        }
    } else if (pixels) {
        memcpy(out, src, pixels * 2u);
    }
}

/* Exact round-to-nearest division for a weighted 5/6-bit component.
 * The largest numerator including the rounding bias is 63*255+127. */
static inline __attribute__((always_inline)) unsigned blend_component(unsigned fg, unsigned bg, unsigned a)
{
    unsigned v = bg * 255u + a * (fg - bg) + 127u;
    return (v + 1u + (v >> 8)) >> 8;
}

static void blend_row(uint8_t *out, const uint8_t *rgb, const uint8_t *alpha, unsigned width)
{
    for (unsigned x = 0; x < width; ++x, out += 2, rgb += 2) {
        unsigned a = alpha[x];
        if (a == 0) {
#if J444_FAST_COMPOSE
            /* 透明边缘不读取颜色，也不触碰背景。 */
            while (x + 1 < width && alpha[x + 1] == 0) {
                ++x;
                out += 2;
                rgb += 2;
            }
#endif
            continue;
        }
        if (a == 255) {
            out[0] = rgb[0];
            out[1] = rgb[1];
            continue;
        }
        unsigned fg = ((unsigned)rgb[0] << 8) | rgb[1];
        unsigned bg = ((unsigned)out[0] << 8) | out[1];
#if J444_FAST_COMPOSE
        /* 红蓝分居两个半字，最大加权值 8032，不会跨半字进位。 */
        unsigned fg_rb = ((fg & 0xf800u) << 5) | (fg & 31u);
        unsigned bg_rb = ((bg & 0xf800u) << 5) | (bg & 31u);
        unsigned v = bg_rb * 255u + a * (fg_rb - bg_rb) + 0x007f007fu;
        unsigned rb = (v + 0x00010001u + ((v >> 8) & 0x00ff00ffu)) >> 8;
        unsigned r = rb >> 16;
        unsigned b = rb & 31u;
        unsigned g = blend_component((fg >> 5) & 63, (bg >> 5) & 63, a);
#else
        unsigned r = blend_component(fg >> 11, bg >> 11, a);
        unsigned g = blend_component((fg >> 5) & 63, (bg >> 5) & 63, a);
        unsigned b = blend_component(fg & 31, bg & 31, a);
#endif
        out[0] = (r << 3) | (g >> 3);
        out[1] = (g << 5) | b;
    }
}

/* Use the free DMA strip directly. Widget image offsets and dimensions are
 * bounded by the resource importer. */
static void draw_widget_image(uint8_t *out, unsigned left, unsigned top, unsigned width,
                              unsigned height, const struct display_widget *widget,
                              int x, int y0, unsigned frame)
{
    int first = (int)top > y0 ? (int)top : y0;
    int end = y0 + widget->height;
    int bottom = top + height;
    if (end > bottom) end = bottom;
    int first_x = x > (int)left ? x : (int)left;
    int end_x = x + widget->width;
    int right = left + width;
    if (end_x > right) end_x = right;
    if (first_x >= end_x || first >= end) return;
    const struct display_widget_image *image = &display_widget_images[widget->first_image + frame];
    const uint8_t *rgb = ad1x_widget_data + image->rgb_offset;
    const uint8_t *alpha = image->alpha_offset == UINT32_MAX ? NULL :
                           ad1x_widget_data + image->alpha_offset;
    unsigned count = end_x - first_x;
    for (int y = first; y < end; ++y) {
        unsigned offset = (y - y0) * widget->width + first_x - x;
        uint8_t *row = out + ((y - top) * width + first_x - left) * 2;
        if (alpha) {
            blend_row(row, rgb + offset * 2, alpha + offset, count);
        } else {
            copy_rgb565_row(row, rgb + offset * 2, count);
        }
    }
}

void ad1x_display_compose_widget(uint8_t *out, unsigned left, unsigned top, unsigned width,
                                 unsigned height, const struct display_widget *widget,
                                 int x, int y, unsigned value)
{
#if J444_FAST_COMPOSE
    /* 先排除不相交的行，再处理控件类型和数字宽度。 */
    if (!widget) {
        return;
    }
    if (y >= (int)(top + height) || y <= (int)top - widget->height) {
        return;
    }
    if (x >= (int)(left + width)) {
        return;
    }
    int widget_width = widget->width;
    if (widget->type == DISPLAY_WIDGET_NUMBER) {
        widget_width *= widget->digits;
    }
    if (x <= (int)left - widget_width) {
        return;
    }
    if (ad1x_display_is_stream_widget(widget)) {
        return;
    }
#else
    if (ad1x_display_is_stream_widget(widget)) {
        return;
    }
    const int widget_width = widget->type == DISPLAY_WIDGET_NUMBER ?
                             widget->width * widget->digits : widget->width;
    if (y <= (int)top - widget->height || y >= (int)(top + height) ||
        x <= (int)left - widget_width || x >= (int)(left + width)) {
        return;
    }
#endif
    if (widget->type == DISPLAY_WIDGET_NUMBER) {
        for (unsigned digit = widget->digits; digit > 0; --digit) {
#if J444_FAST_COMPOSE
            int digit_x = x + (int)((digit - 1) * widget->width);
            if (digit_x + widget->width <= (int)left) {
                break;
            }
            if (digit_x >= (int)(left + width)) {
                value /= 10;
                continue;
            }
#endif
            unsigned glyph = value % 10;
            if (!value && digit != widget->digits && !widget->leading_zero) {
                glyph = 10;
            }
            draw_widget_image(out, left, top, width, height, widget,
                              x + (int)((digit - 1) * widget->width), y, glyph);
            value /= 10;
        }
    } else {
        draw_widget_image(out, left, top, width, height, widget, x, y, value);
    }
}

struct widget_overlay {
    const struct display_widget *widgets;
    const struct display_widget_state *state;
    unsigned count;
};

static void compose_rect(void *context, uint8_t *out, unsigned left, unsigned top,
                         unsigned width, unsigned height)
{
    const struct widget_overlay *scene = context;
    for (unsigned i = 0; i < scene->count; ++i) {
        const struct display_widget_state *state = &scene->state[i];
        if (!state->hidden) {
            ad1x_display_compose_widget(out, left, top, width, height, &scene->widgets[i],
                                        state->x, state->y, state->value);
        }
    }
}

#if DISPLAY_ASSET_CODEC == DISPLAY_CODEC_JPEG
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
enum jpeg_footer_mode {
    JPEG_FOOTER_DISABLED,
    JPEG_FOOTER_PAINT,
    JPEG_FOOTER_KEEP,
    JPEG_FOOTER_SKIP_REST,
};
#endif

struct jpeg_render {
    display_overlay_fn overlay;
    void *context;
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
    enum jpeg_footer_mode footer_mode;
#endif
};

#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
/* 首帧把不透明 RGB565 底栏复制到送屏缓冲，覆盖对应的背景行。 */
static void paint_footer(uint8_t *output, unsigned x, unsigned y, unsigned width, unsigned height)
{
    const unsigned footer_y = DISPLAY_ASSET_STATIC_FOOTER_Y;
    const uint8_t *footer = ad1x_widget_data + DISPLAY_ASSET_STATIC_FOOTER_OFFSET;
    unsigned row_end = y + height;
    unsigned row = y;
    if (row < footer_y) {
        row = footer_y;
    }
    for (; row < row_end; ++row) {
        const uint8_t *source = footer + (row - footer_y) * DISPLAY_ROW_BYTES + x * 2;
        uint8_t *destination = output + (row - y) * width * 2;
        copy_rgb565_row(destination, source, width);
    }
}
#endif

static int draw_jpeg_block(void *context, const uint16_t *pixels, unsigned x, unsigned y,
                           unsigned width, unsigned height)
{
    struct jpeg_render *render = context;
#if defined(DISPLAY_ASSET_JPEG_444)
    /* 444 每个 DMA 块为 64×8，缓冲按提交顺序交替（包括跨行）。 */
    if (pixels != line_buffer[0] && pixels != line_buffer[1]) return 0;
    uint8_t *out = (uint8_t *)pixels;
#else
    uint8_t *out = (uint8_t *)line_buffer[(x / UI_JPEG_LCD_WIDTH) & 1];
    if ((const void *)out != pixels) return 0;
#endif
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
    if (render->footer_mode == JPEG_FOOTER_SKIP_REST) {
        return 1;
    }
    if (render->footer_mode == JPEG_FOOTER_KEEP) {
        const unsigned footer_y = DISPLAY_ASSET_STATIC_FOOTER_Y;
        if (y >= footer_y) {
            /* 停止提交 DMA 前排空旧传输，避免后续解码覆盖尚在发送的缓冲。 */
            if (display_port_dma_wait() != 0) {
                return 0;
            }
            render->footer_mode = JPEG_FOOTER_SKIP_REST;
            return 1;
        }
        if (y + height > footer_y) {
            height = footer_y - y;
        }
    }
#endif
#if defined(DISPLAY_ASSET_JPEG_444) && DISPLAY_PROFILE_ENABLE && AD1X_DISPLAY_JPEG_PROFILE_STAGES
    display_port_profile(DISPLAY_PROFILE_COMPOSE, 1);
#endif
    if (render->overlay) render->overlay(render->context, out, x, y, width, height);
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
    if (render->footer_mode == JPEG_FOOTER_PAINT) {
        paint_footer(out, x, y, width, height);
    }
#endif
#if !AD1X_DISPLAY_JPEG_PROFILE_MCU_LOAD && !(defined(DISPLAY_ASSET_JPEG_444) && DISPLAY_PROFILE_ENABLE && AD1X_DISPLAY_JPEG_PROFILE_STAGES)
    display_port_profile(DISPLAY_PROFILE_DECODE, 0);
#endif
#if defined(DISPLAY_ASSET_JPEG_444) && DISPLAY_PROFILE_ENABLE && AD1X_DISPLAY_JPEG_PROFILE_STAGES
    display_port_profile(DISPLAY_PROFILE_COMPOSE, 0);
#else
    display_port_profile(DISPLAY_PROFILE_DMA, 1);
#endif
    int result = gc9307_begin_rect(x, y, width, height);
    if (!result) result = display_port_dma_submit(out, width * height * 2);
    display_port_profile(DISPLAY_PROFILE_DMA, 0);
#if !AD1X_DISPLAY_JPEG_PROFILE_MCU_LOAD && !(defined(DISPLAY_ASSET_JPEG_444) && DISPLAY_PROFILE_ENABLE && AD1X_DISPLAY_JPEG_PROFILE_STAGES)
    display_port_profile(DISPLAY_PROFILE_DECODE, 1);
#endif
    display_port_watchdog();
    return result == 0;
}

static int draw_frame(const uint8_t *frame, size_t size, display_overlay_fn overlay, void *context,
                      int use_static_footer)
{
    struct jpeg_render render = {.overlay = overlay, .context = context};
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
    if (use_static_footer) {
#if defined(DISPLAY_ASSET_JPEG_444)
        /* 通用性能验证：每帧完整解码、完整送屏，底栏仅作为普通合成内容。 */
        render.footer_mode = JPEG_FOOTER_PAINT;
#else
        if (footer_on_screen) {
            render.footer_mode = JPEG_FOOTER_KEEP;
        } else {
            render.footer_mode = JPEG_FOOTER_PAINT;
        }
#endif
    }
#else
    (void)use_static_footer;
#endif
    display_port_profile(DISPLAY_PROFILE_FRAME, 1);
#if !AD1X_DISPLAY_JPEG_PROFILE_MCU_LOAD && !(defined(DISPLAY_ASSET_JPEG_444) && DISPLAY_PROFILE_ENABLE && AD1X_DISPLAY_JPEG_PROFILE_STAGES)
    display_port_profile(DISPLAY_PROFILE_DECODE, 1);
#endif
#if defined(DISPLAY_ASSET_JPEG_444)
    int status = ui_jpeg444_draw_lcd(frame, size, line_buffer, draw_jpeg_block, &render);
#else
    int status = ui_jpeg_draw_lcd(frame, size, line_buffer, draw_jpeg_block, &render);
#endif
#if defined(DISPLAY_ASSET_JPEG_444) && DISPLAY_PROFILE_ENABLE && AD1X_DISPLAY_JPEG_PROFILE_STAGES
    /* Keep nonzero stage until the physically last DMA has completed. */
    display_port_profile(DISPLAY_PROFILE_DMA, 1);
    if (gc9307_end_frame() != 0) status = -1;
    display_port_profile(DISPLAY_PROFILE_DMA, 0);
    display_port_profile(DISPLAY_PROFILE_DECODE, 0);
    display_port_profile(DISPLAY_PROFILE_FRAME, 0);
#else
    display_port_profile(DISPLAY_PROFILE_DECODE, 0);
    if (gc9307_end_frame() != 0) status = -1;
    display_port_profile(DISPLAY_PROFILE_FRAME, 0);
#endif
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
    footer_on_screen = use_static_footer && status == 0;
#endif
    return status;
}
#else
static int draw_frame(const uint8_t *frame, size_t size, display_overlay_fn overlay, void *context,
                      int use_static_footer)
{
    (void)use_static_footer;
    if (!frame || !size || decoder_begin(frame, size) != 0) {
        return -1;
    }

    int frame_open = 0;
    int status = 0;
    display_port_profile(DISPLAY_PROFILE_FRAME, 1);
    for (unsigned strip = 0; strip < STRIP_COUNT; ++strip) {
        uint8_t *out = line_buffer + (strip & 1) * DISPLAY_STRIP_BYTES;
        display_port_profile(DISPLAY_PROFILE_DECODE, 1);
        status = decoder_strip(out, strip);
        if (!status && overlay) {
            overlay(context, out, 0, strip * DISPLAY_STRIP_ROWS, DISPLAY_WIDTH, DISPLAY_STRIP_ROWS);
        }
        display_port_profile(DISPLAY_PROFILE_DECODE, 0);
        if (status != 0) {
            break;
        }
        if (!frame_open) {
            status = gc9307_begin_frame();
            if (status != 0) {
                break;
            }
            frame_open = 1;
        }
        display_port_profile(DISPLAY_PROFILE_DMA, 1);
        status = display_port_dma_submit(out, DISPLAY_STRIP_BYTES);
        display_port_profile(DISPLAY_PROFILE_DMA, 0);
        if (status != 0) {
            break;
        }
    }
    if (frame_open) {
        display_port_profile(DISPLAY_PROFILE_DMA, 1);
        if (gc9307_end_frame() != 0) {
            status = -1;
        }
        display_port_profile(DISPLAY_PROFILE_DMA, 0);
    }
    display_port_profile(DISPLAY_PROFILE_FRAME, 0);
    return status;
}

#endif /* JPEG / strip rendering */

/*
 * 给显示调试使用，将一帧压缩数据解码后刷满屏幕。frame 指向当前固件所选
 * 编码的一帧数据，size 是它的字节数。返回 0 时整帧已发送完成。
 */
int ad1x_display_draw(const uint8_t *frame, size_t size)
{
    return draw_frame(frame, size, NULL, NULL, 0);
}

static int draw_picture(unsigned index, display_overlay_fn overlay, void *context, int use_static_footer)
{
    if (index >= PICTURE_COUNT) {
        return -1;
    }
    const struct display_picture *pic = &display_pictures[index];
    if (pic->offset >= DISPLAY_ASSET_SIZE || pic->size > DISPLAY_ASSET_SIZE - pic->offset) {
        return -1;
    }
    return draw_frame(ad1x_picture_data + pic->offset, pic->size, overlay, context, use_static_footer);
}

/*
 * 按全局图片索引直接刷一张背景。index 是资源表 display_pictures[] 的下标，
 * 从 0 开始。这条调试路径只使用背景资源，返回 0 表示刷屏完成。
 */
int ad1x_display_draw_frame(unsigned index)
{
    return draw_picture(index, NULL, NULL, 0);
}

/*
 * 取得有效页面的只读控件表。表长是 page->widget_count，返回表的第 i 项
 * 对应 UI 任务中该页运行时状态的第 i 项，供更新控件和合成画面时使用。
 */
const struct display_widget *ad1x_display_widgets(const struct display_page *page)
{
    return display_widgets + page->first_widget;
}

/*
 * 刷新当前页的背景和可见控件。frame 是从 0 开始的页内帧号。
 * state 按本页控件表顺序提供位置、数值、图片帧号和显隐状态。页面没有控件时
 * 允许传 NULL。返回 0 表示整帧成功，帧号无效或刷屏失败时返回非零。
 */
int ad1x_display_draw_page(const struct display_page *page, unsigned frame,
                          const struct display_widget_state *state)
{
    if (frame >= page->frame_count || (page->widget_count && !state)) {
        return -1;
    }
    struct widget_overlay scene = {ad1x_display_widgets(page), state, page->widget_count};
    /* 最上方的不透明全屏控件提供底图，只合成它上面的控件。 */
    for (unsigned index = scene.count; index > 0; --index) {
        const struct display_widget *widget = &scene.widgets[index - 1];
        if (ad1x_display_is_stream_widget(widget) && !scene.state[index - 1].hidden) {
            unsigned selected_frame = scene.state[index - 1].value;
            scene.widgets += index;
            scene.state += index;
            scene.count -= index;
            return ad1x_display_draw_q55_widget(widget, selected_frame,
                                               scene.count ? compose_rect : NULL, &scene);
        }
    }
    return ad1x_display_draw_with_overlay(page, frame, scene.count ? compose_rect : NULL, &scene);
}

int ad1x_display_is_stream_widget(const struct display_widget *widget)
{
    if (widget == NULL) {
        return 0;
    }
    return widget->type == DISPLAY_WIDGET_Q55 || widget->type == DISPLAY_WIDGET_STREAM;
}

int ad1x_display_draw_q55_widget(const struct display_widget *widget, unsigned frame,
                                display_overlay_fn overlay, void *context)
{
    if (!ad1x_display_is_stream_widget(widget)) {
        return -1;
    }
    if (frame >= widget->image_count) {
        return -1;
    }
    return draw_picture(widget->first_image + frame, overlay, context, 0);
}

int ad1x_display_draw_with_overlay(const struct display_page *page, unsigned frame,
                                  display_overlay_fn overlay, void *context)
{
    if (!page || frame >= page->frame_count) {
        return -1;
    }
    /* 导入的固定底栏为该资源包的页面共享区域，直接刷背景的调试接口不使用它。 */
    return draw_picture(page->first_frame + frame, overlay, context, 1);
}

const struct display_widget *ad1x_display_find_widget(uint32_t id)
{
    const unsigned count = DISPLAY_WIDGET_COUNT;
    for (unsigned i = 0; i < count; ++i) {
        if (display_widgets[i].id == id) {
            return &display_widgets[i];
        }
    }
    return NULL;
}

/*
 * 按屏幕坐标从顶层向底层查找可见的交互控件，命中后返回配置的动作 ID。
 * 数字控件按所有数位的总宽度计算矩形范围。没有命中有效动作时返回 0。
 */
uint16_t ad1x_display_hit_action(const struct display_page *page,
                                 const struct display_widget_state *state, unsigned x, unsigned y)
{
    const struct display_widget *widgets = ad1x_display_widgets(page);
    for (unsigned i = page->widget_count; i > 0; --i) {
        const struct display_widget *widget = &widgets[i - 1];
        const struct display_widget_state *current = &state[i - 1];
        unsigned width = widget->width;
        if (widget->type == DISPLAY_WIDGET_NUMBER) {
            width *= widget->digits;
        }
        if (widget->action && !current->hidden && x >= current->x && x - current->x < width &&
            y >= current->y && y - current->y < widget->height) {
            return widget->action;
        }
    }
    return 0;
}

/*
 * 按资源 ID 查找页面，并检查背景范围和控件范围是否能在本固件中使用。
 * 常用于业务切页和单次动画自动接续。页面不存在或范围无效时返回 NULL。
 */
const struct display_page *ad1x_display_find_page(uint32_t id)
{
    for (unsigned i = 0; i < sizeof(display_pages) / sizeof(display_pages[0]); ++i) {
        const struct display_page *page = &display_pages[i];
        if (page->id == id && page->first_frame < PICTURE_COUNT && page->frame_count &&
            page->frame_count <= PICTURE_COUNT - page->first_frame &&
            page->first_widget <= DISPLAY_WIDGET_COUNT && page->widget_count <= DISPLAY_MAX_WIDGETS &&
            page->widget_count <= DISPLAY_WIDGET_COUNT - page->first_widget) {
            return page;
        }
    }
    return NULL;
}

/*
 * 取得上电要显示的页面。优先选择有效的开机页，其次尝试资源表首项。
 * 返回 NULL 表示两者都无法使用，由 UI 任务处理启动错误。
 */
const struct display_page *ad1x_display_start_page(void)
{
    const struct display_page *page = ad1x_display_find_page(DISPLAY_PAGE_POWER_ON);
    return page ? page : ad1x_display_find_page(display_pages[0].id);
}
#endif
