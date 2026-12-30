#include "../../display/display_config.h"
#if AD1X_DISPLAY_LEGACY_UI

#include "ui_core.h"
#include "ui_ll.h"
#include "ui_ascii_font.h"
#include "../ui_main.h"
#include "../../display/display.h"
#include "../../display/display_port.h"
#include "my_malloc.h"
#include <limits.h>

#define UI_HIDDEN (1u << UI_OBJ_STATE_HIDDEN)

enum {
    UI_PAGE_SLOTS = 2,
    UI_BACKGROUND_COUNT = 2,
    UI_WIDGET_CAPACITY = DISPLAY_MAX_WIDGETS * UI_BACKGROUND_COUNT,
#if AD1X_J444_COMPACT_RAM && AD1X_DISPLAY_USE_JPEG && AD1X_DISPLAY_JPEG_444 && AD1X_DISPLAY_JPEG_QUALITY == 55
    UI_INLINE_WIDGETS = 16,
#else
    UI_INLINE_WIDGETS = DISPLAY_MAX_WIDGETS,
#endif
    UI_EXTRA_WIDGETS = UI_WIDGET_CAPACITY - UI_INLINE_WIDGETS,
};

struct ui_text {
    const char *value;
    u16 color;
    u16 height;
};

struct ui_widget {
    const struct display_widget *resource;
    union {
        u32 value;
        struct ui_text *text;
    };
    int16_t x, y;
    u8 state;
    u8 is_text;
    u8 owner; /* 0 for controls shared by both backgrounds. */
};

struct ui_background {
    const struct display_page *resource;
    u16 frame;
    u8 state;
};

struct ui_runtime_page {
    ui_page_t handle;
    ImageInfo_t picture;
    struct ui_background backgrounds[UI_BACKGROUND_COUNT];
    struct ui_widget widgets[UI_INLINE_WIDGETS];
    struct ui_widget *extra;
    u8 widget_count;
    bool used;
};

_Static_assert(sizeof(void *) != 4 || sizeof(struct ui_widget) == 16,
               "Legacy UI widget state exceeds its RAM budget");

/* 当前页和预备页各保留常用控件，超出后按页分配扩展区。 */
static struct ui_runtime_page pages[UI_PAGE_SLOTS];
static struct ui_runtime_page *presented_page;
static disp_drv_t display;
static bool display_failed;
static int battery_value, oil_value;
static u8 bindings_seen;
static u32 fps_start;
static unsigned fps_frames, fps_value;
#if AD1X_DISPLAY_TIMING
static unsigned timed_frames;
static u32 peak_ticks;
#endif

static struct ui_runtime_page *runtime_page(const ui_page_t *handle)
{
    for (unsigned i = 0; i < UI_PAGE_SLOTS; ++i) {
        if (handle == &pages[i].handle && pages[i].used) return &pages[i];
    }
    return NULL;
}

static struct ui_runtime_page *allocate_page(void)
{
    for (unsigned i = 0; i < UI_PAGE_SLOTS; ++i) {
        if (!pages[i].used) {
            struct ui_runtime_page *page = &pages[i];
            page->used = true;
            return page;
        }
    }
    return NULL;
}

static struct ui_widget *widget_at(struct ui_runtime_page *page, unsigned index)
{
    if (index < UI_INLINE_WIDGETS) return &page->widgets[index];
    return &page->extra[index - UI_INLINE_WIDGETS];
}

static void trim_widgets(struct ui_runtime_page *page, unsigned count)
{
    while (page->widget_count > count) {
        struct ui_widget *widget = widget_at(page, --page->widget_count);
        if (widget->is_text) my_free(widget->text);
    }
    if (page->widget_count <= UI_INLINE_WIDGETS && page->extra) {
        my_free(page->extra);
        page->extra = NULL;
    }
}

static void release_page(struct ui_runtime_page *page)
{
    if (!page) return;
    for (unsigned i = 0; i < PAGE_MAX; ++i) {
        if (page_manage_array[i] == &page->handle) page_manage_array[i] = NULL;
    }
    trim_widgets(page, 0);
    memset(page->backgrounds, 0, sizeof(page->backgrounds));
    page->handle.pic = NULL;
    page->used = false;
}

void ui_core_init(void)
{
    fps_start = display_port_ticks();
}

disp_drv_t *ui_get_disp_drv(void)
{
    return &display;
}

u8 ui_get_refr_state(void)
{
    return display.flushing;
}

bool ui_legacy_display_failed(void)
{
    return display_failed;
}

void freeList(ui_page_t **handle)
{
    if (!handle) return;
    struct ui_runtime_page *page = runtime_page(*handle);
    *handle = NULL;
    if (!page) return;
    /* ui_show_resource_page releases its old handle before drawing the new page. */
    if (page == presented_page && display.disp_page && display.disp_page != &page->handle) return;
    if (page == presented_page) presented_page = NULL;
    if (display.disp_page == &page->handle) display.disp_page = NULL;
    release_page(page);
}

static struct ui_widget *find_widget(struct ui_runtime_page *page, img_id_t id)
{
    if (!page) return NULL;
    for (unsigned i = 0; i < page->widget_count; ++i) {
        struct ui_widget *widget = widget_at(page, i);
        if (widget->resource->id == id) return widget;
    }
    return NULL;
}

static int background_index(const struct ui_runtime_page *page, img_id_t id)
{
    if (page) {
        for (unsigned i = 0; i < UI_BACKGROUND_COUNT; ++i) {
            if (page->backgrounds[i].resource && page->backgrounds[i].resource->id == id) return i;
        }
    }
    return -1;
}

static void update_picture(struct ui_runtime_page *page)
{
    page->handle.pic = NULL;
    for (unsigned i = 0; i < UI_BACKGROUND_COUNT; ++i) {
        const struct display_page *resource = page->backgrounds[i].resource;
        if (resource) {
            page->picture = (ImageInfo_t){.id = resource->id, .number = resource->frame_count,
                                         .rect = {0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT}};
            page->handle.pic = &page->picture;
            return;
        }
    }
}

static u8 number_binding(const struct display_widget *resource)
{
    if (resource->value_source == DISPLAY_VALUE_BATTERY) return UI_NUMBER_BINDING_BATTERY;
    if (resource->value_source == DISPLAY_VALUE_OIL) return UI_NUMBER_BINDING_OIL;
    return UI_NUMBER_BINDING_MANUAL;
}

static u32 clamped_number(const struct display_widget *resource, int value)
{
    u32 clamped = value < 0 ? 0 : (u32)value;
    if (clamped < resource->minimum) return resource->minimum;
    return clamped > resource->maximum ? resource->maximum : clamped;
}

static bool add_widget(struct ui_runtime_page *page, const struct display_widget *resource, u8 owner)
{
    if (find_widget(page, resource->id)) return true;
    if (page->widget_count == UI_WIDGET_CAPACITY) return false;
    if (page->widget_count == UI_INLINE_WIDGETS && !page->extra) {
        page->extra = my_malloc(UI_EXTRA_WIDGETS * sizeof(*page->extra), MM_NONE);
        if (!page->extra) return false;
    }
    u32 value = resource->initial;
    u8 binding = number_binding(resource);
    if (resource->type == DISPLAY_WIDGET_NUMBER && (bindings_seen & (1u << binding))) {
        value = clamped_number(resource, binding == UI_NUMBER_BINDING_BATTERY ? battery_value : oil_value);
    }
    /* 控件先采用编辑器导出的坐标和显隐设置，业务可在运行时覆盖。 */
    struct ui_widget *widget = widget_at(page, page->widget_count++);
    *widget = (struct ui_widget){.resource = resource, .value = value,
                                .x = resource->x, .y = resource->y, .owner = owner,
                                .state = resource->initial_hidden ? UI_HIDDEN : 0};
    return true;
}

static bool add_overlays(struct ui_runtime_page *page, unsigned layer)
{
    const struct display_page *resource = page->backgrounds[layer].resource;
    const struct display_widget *widgets = ad1x_display_widgets(resource);
    unsigned before = page->widget_count;
    /* 按导出顺序加入控件，刷新时按同样的顺序叠在背景上。 */
    for (unsigned i = 0; i < resource->widget_count; ++i) {
        if (!add_widget(page, &widgets[i], layer + 1)) {
            trim_widgets(page, before);
            return false;
        }
    }
    return true;
}

static int add_background(struct ui_runtime_page *page, const struct display_page *resource)
{
    if (resource->frame_count > UINT16_MAX) return -1;
    int existing = background_index(page, resource->id);
    if (existing >= 0) return existing;
    for (unsigned i = 0; i < UI_BACKGROUND_COUNT; ++i) {
        if (!page->backgrounds[i].resource) {
            page->backgrounds[i] = (struct ui_background){.resource = resource};
            update_picture(page);
            return i;
        }
    }
    return -1;
}

bool ui_project_load_page(ui_page_t **handle, img_id_t slot)
{
    if (handle == NULL) {
        return false;
    }
    if (*handle != NULL) {
        /* 已装载的页面只能按原来的资源 ID 复用。 */
        if (runtime_page(*handle) == NULL) {
            return false;
        }
        if ((*handle)->pic == NULL) {
            return false;
        }
        return (*handle)->pic->id == slot;
    }
    const struct display_page *resource = ad1x_display_find_page(slot);
    if (resource == NULL) {
        return false;
    }
    struct ui_runtime_page *page = allocate_page();
    if (page == NULL) {
        return false;
    }

    /* 先装全屏背景，再挂上属于该背景的图片、文字和数字控件。 */
    int background_layer = add_background(page, resource);
    if (background_layer < 0) {
        release_page(page);
        return false;
    }
    if (!add_overlays(page, background_layer)) {
        release_page(page);
        return false;
    }
    *handle = &page->handle;
    return true;
}

bool ui_page_add_alternate(ui_page_t *handle, img_id_t slot)
{
    struct ui_runtime_page *page = runtime_page(handle);
    const struct display_page *resource = ad1x_display_find_page(slot);
    if (!page || !resource) return false;
    int layer = background_index(page, slot);
    if (layer >= 0) return add_overlays(page, layer);
    layer = add_background(page, resource);
    if (layer < 0) return false;
    if (add_overlays(page, layer)) return true;
    page->backgrounds[layer].resource = NULL;
    update_picture(page);
    return false;
}

void ui_img_add_by_id(ui_page_t **handle, img_id_t id)
{
    if (!handle) return;
    const struct display_page *resource = ad1x_display_find_page(id);
    const struct display_widget *widget = resource ? NULL : ad1x_display_find_widget(id);
    if (!resource && !widget) return;
    struct ui_runtime_page *page = *handle ? runtime_page(*handle) : allocate_page();
    if (!page) return;
    bool added = resource ? add_background(page, resource) >= 0 : add_widget(page, widget, 0);
    if (added) *handle = &page->handle;
    else if (!*handle) release_page(page);
}

void ui_img_add_slot_overlays(ui_page_t **handle, img_id_t slot)
{
    struct ui_runtime_page *page = handle ? runtime_page(*handle) : NULL;
    int layer = background_index(page, slot);
    if (layer >= 0) add_overlays(page, layer);
}

void ui_img_del_by_id(ui_page_t **handle, img_id_t id)
{
    struct ui_runtime_page *page = handle ? runtime_page(*handle) : NULL;
    if (!page) return;
    int layer = background_index(page, id);
    unsigned kept = 0;
    for (unsigned i = 0; i < page->widget_count; ++i) {
        struct ui_widget *widget = widget_at(page, i);
        if (widget->resource->id == id || (layer >= 0 && widget->owner == layer + 1)) {
            if (widget->is_text) my_free(widget->text);
        } else {
            *widget_at(page, kept++) = *widget;
        }
    }
    page->widget_count = kept;
    trim_widgets(page, kept);
    if (layer >= 0) {
        page->backgrounds[layer].resource = NULL;
        update_picture(page);
    }
    if (!page->handle.pic && !kept) freeList(handle);
}

img_id_t ui_power_on_slot(void)
{
    const struct display_page *resource = ad1x_display_start_page();
    return resource ? resource->id : 0;
}

void ui_set_disp_page(ui_page_t *handle)
{
    if (handle && !runtime_page(handle)) return;
    if (handle == display.disp_page) return;
    struct ui_runtime_page *pending = runtime_page(display.disp_page);
    if (pending != presented_page) release_page(pending);
    display.disp_page = handle;
    if (!handle) {
        release_page(presented_page);
        presented_page = NULL;
    }
}

u16 ui_obj_img_get_number(ui_page_t *handle, img_id_t id)
{
    struct ui_runtime_page *page = runtime_page(handle);
    int layer = background_index(page, id);
    if (layer >= 0) return page->backgrounds[layer].resource->frame_count;
    struct ui_widget *widget = find_widget(page, id);
    return widget ? widget->resource->image_count : 0;
}

static unsigned q55_overlay_start(struct ui_runtime_page *page, unsigned owner)
{
    for (unsigned index = page->widget_count; index > 0; --index) {
        const struct ui_widget *widget = widget_at(page, index - 1);
        if (widget->is_text || (widget->state & UI_HIDDEN)) {
            continue;
        }
        if (widget->owner != 0 && widget->owner != owner) {
            continue;
        }
        if (ad1x_display_is_stream_widget(widget->resource)) {
            return index;
        }
    }
    return 0;
}

img_id_t ui_page_playback_id(ui_page_t *handle, img_id_t background_id)
{
    struct ui_runtime_page *page = runtime_page(handle);
    int layer = background_index(page, background_id);
    if (layer >= 0) {
        unsigned start = q55_overlay_start(page, layer + 1);
        if (start > 0) {
            return widget_at(page, start - 1)->resource->id;
        }
    }
    return background_id;
}

void ui_obj_img_set_src(ui_page_t *handle, img_id_t id, u16 num)
{
    struct ui_runtime_page *page = runtime_page(handle);
    int layer = background_index(page, id);
    if (layer >= 0) {
        struct ui_background *background = &page->backgrounds[layer];
        if (num < background->resource->frame_count) {
            background->frame = num;
            background->state &= ~UI_HIDDEN;
        }
        return;
    }
    struct ui_widget *widget = find_widget(page, id);
    if (widget && !widget->is_text && num < widget->resource->image_count) {
        if (widget->resource->type == DISPLAY_WIDGET_IMAGE || ad1x_display_is_stream_widget(widget->resource)) {
            widget->value = num;
        }
        widget->state &= ~UI_HIDDEN;
    }
}

void ui_obj_img_set_pos(ui_page_t *handle, img_id_t id, Rect_t pos)
{
    struct ui_widget *widget = find_widget(runtime_page(handle), id);
    if (widget && !ad1x_display_is_stream_widget(widget->resource)) {
        widget->x = MAX(INT16_MIN, MIN(pos.x, INT16_MAX));
        widget->y = MAX(INT16_MIN, MIN(pos.y, INT16_MAX));
    }
}

static u8 *state_for_id(ui_page_t *handle, img_id_t id)
{
    struct ui_runtime_page *page = runtime_page(handle);
    int layer = background_index(page, id);
    if (layer >= 0) return &page->backgrounds[layer].state;
    struct ui_widget *widget = find_widget(page, id);
    return widget ? &widget->state : NULL;
}

void ui_img_add_state(ui_page_t *page, img_id_t id, ui_obj_state_t state)
{
    u8 *bits = state_for_id(page, id);
    if (bits && (unsigned)state <= UI_OBJ_STATE_MAX) *bits |= 1u << state;
}

void ui_img_del_state(ui_page_t *page, img_id_t id, ui_obj_state_t state)
{
    u8 *bits = state_for_id(page, id);
    if (bits && (unsigned)state <= UI_OBJ_STATE_MAX) *bits &= ~(1u << state);
}

bool ui_img_state_get(ui_page_t *page, img_id_t id, ui_obj_state_t state)
{
    u8 *bits = state_for_id(page, id);
    return bits && (unsigned)state <= UI_OBJ_STATE_MAX && (*bits & (1u << state));
}

void ui_text_add_by_id(ui_page_t **handle, img_id_t id, const char *value, u16 height, u16 color)
{
    if (!handle || !value || height < 4 || height > 256) return;
    ui_img_add_by_id(handle, id);
    struct ui_widget *widget = find_widget(runtime_page(*handle), id);
    if (!widget) return;
    struct ui_text *text = widget->is_text ? widget->text : my_malloc(sizeof(*text), MM_NONE);
    if (!text) return;
    *text = (struct ui_text){.value = value, .height = height, .color = color};
    widget->is_text = 1;
    widget->text = text;
}

bool ui_obj_text_set(ui_page_t *page, img_id_t id, const char *value)
{
    struct ui_widget *widget = find_widget(runtime_page(page), id);
    if (!widget || !widget->is_text || !value) return false;
    widget->text->value = value;
    return true;
}

static void set_number(struct ui_widget *widget, int value)
{
    widget->value = clamped_number(widget->resource, value);
    widget->state &= ~UI_HIDDEN;
}

bool ui_number_set(ui_page_t *page, img_id_t id, int value)
{
    struct ui_widget *widget = find_widget(runtime_page(page), id);
    if (!widget || widget->is_text || widget->resource->type != DISPLAY_WIDGET_NUMBER) return false;
    set_number(widget, value);
    return true;
}

static bool matches_binding(const struct ui_widget *widget, u8 binding)
{
    return !widget->is_text && widget->resource->type == DISPLAY_WIDGET_NUMBER &&
           number_binding(widget->resource) == binding;
}

bool ui_numbers_has_binding(ui_page_t *handle, u8 binding)
{
    struct ui_runtime_page *page = runtime_page(handle);
    if (!page) return false;
    for (unsigned i = 0; i < page->widget_count; ++i) {
        if (matches_binding(widget_at(page, i), binding)) return true;
    }
    return false;
}

void ui_numbers_set_binding(ui_page_t *handle, u8 binding, int value)
{
    if (binding == UI_NUMBER_BINDING_BATTERY || binding == UI_NUMBER_BINDING_OIL) {
        if (binding == UI_NUMBER_BINDING_BATTERY) battery_value = value;
        else oil_value = value;
        bindings_seen |= 1u << binding;
    }
    struct ui_runtime_page *page = runtime_page(handle);
    if (!page) return;
    for (unsigned i = 0; i < page->widget_count; ++i) {
        struct ui_widget *widget = widget_at(page, i);
        if (matches_binding(widget, binding)) set_number(widget, value);
    }
}

void ui_numbers_init_slot(ui_page_t *handle, img_id_t slot)
{
    struct ui_runtime_page *page = runtime_page(handle);
    int layer = background_index(page, slot);
    if (layer < 0) return;
    for (unsigned i = 0; i < page->widget_count; ++i) {
        struct ui_widget *widget = widget_at(page, i);
        if (widget->owner == layer + 1 && !widget->is_text && widget->resource->type == DISPLAY_WIDGET_NUMBER) {
            set_number(widget, widget->resource->initial);
        }
    }
}

bool ui_page_uses_editor_layout(ui_page_t *page)
{
    return runtime_page(page) && page->pic;
}

#define UI_TEXT_MAX_CHARS 64

static void ui_draw_text(const struct ui_text *text, int x, int y, const Rect_t *bulk,
                         u8 *draw_buf, u32 row_bytes)
{
    int height = text->height;
    int width = (height * 6 + 7) / 8;
    int top = MAX(bulk->y, y);
    int bottom = MIN(bulk->y + bulk->height, y + height);
    int screen_right = bulk->x + bulk->width;
    if (top >= bottom || x >= screen_right) {
        return;
    }
    int edge[6];
    for (int col = 0; col < 6; ++col) {
        edge[col] = (col * width + 5) / 6;
    }
    const u8 hi = text->color >> 8;
    const u8 lo = text->color;
    for (unsigned i = 0; i < UI_TEXT_MAX_CHARS && x < screen_right && text->value[i]; ++i, x += width) {
        if (x + edge[5] <= bulk->x) {
            continue;
        }
        unsigned char code = (unsigned char)text->value[i];
        const u8 *glyph = ui_ascii_font[code < 128 ? code : '?'];
        for (int row = 0; row < 7; ++row) {
            if (glyph[row] == 0) {
                continue;
            }
            int y_start = MAX(y + (row * height + 7) / 8, top);
            int y_end = MIN(y + ((row + 1) * height + 7) / 8, bottom);
            if (y_start >= y_end) {
                continue;
            }
            for (int col = 0; col < 5; ++col) {
                if (!(glyph[row] & (16u >> col))) {
                    continue;
                }
                int left = MAX(x + edge[col], bulk->x);
                int right = MIN(x + edge[col + 1], screen_right);
                for (int y = y_start; left < right && y < y_end; ++y) {
                    u8 *out = draw_buf + (y - bulk->y) * row_bytes + (left - bulk->x) * 2;
                    for (int px = left; px < right; ++px) {
                        *out++ = hi;
                        *out++ = lo;
                    }
                }
            }
        }
    }
}

#if AD1X_J444_OVERLAY_MAP && AD1X_DISPLAY_USE_JPEG && AD1X_DISPLAY_JPEG_444 && AD1X_DISPLAY_JPEG_QUALITY == 55
#define UI_USE_TILE_MAP 1
#else
#define UI_USE_TILE_MAP 0
#endif

struct legacy_overlay {
    struct ui_runtime_page *page;
    unsigned owner;
    unsigned start;
#if UI_USE_TILE_MAP
    /* 64×8 送屏块，每行 5 位。只在本帧同步刷新期间有效。 */
    u8 rows[(DISPLAY_HEIGHT + 7) / 8];
#endif
};

#if UI_USE_TILE_MAP
static void prepare_overlay_map(struct legacy_overlay *scene)
{
    for (unsigned i = scene->start; i < scene->page->widget_count; ++i) {
        const struct ui_widget *widget = widget_at(scene->page, i);
        if (widget->state & UI_HIDDEN) {
            continue;
        }
        if (widget->owner && widget->owner != scene->owner) {
            continue;
        }
        int width, height;
        if (widget->is_text) {
            const struct ui_text *text = widget->text;
            if (!text || !text->value) {
                continue;
            }
            unsigned count = 0;
            while (count < UI_TEXT_MAX_CHARS && text->value[count]) {
                ++count;
            }
            height = text->height;
            width = ((height * 6 + 7) / 8) * (int)count;
        } else {
            const struct display_widget *resource = widget->resource;
            if (!resource || ad1x_display_is_stream_widget(resource)) {
                continue;
            }
            height = resource->height;
            width = resource->width;
            if (resource->type == DISPLAY_WIDGET_NUMBER) {
                width *= resource->digits;
            }
        }
        int left = MAX(0, widget->x);
        int top = MAX(0, widget->y);
        int right = MIN(DISPLAY_WIDTH, widget->x + width);
        int bottom = MIN(DISPLAY_HEIGHT, widget->y + height);
        if (left >= right || top >= bottom) {
            continue;
        }
        unsigned columns = 0;
        for (int col = left / 64; col <= (right - 1) / 64; ++col) {
            columns |= 1u << col;
        }
        for (int row = top / 8; row <= (bottom - 1) / 8; ++row) {
            scene->rows[row] |= columns;
        }
    }
}

/* 防止链接优化将字体和图片合成的大栈帧并入空块判断。 */
__attribute__((noinline))
#endif

static void compose(void *context, uint8_t *pixels, unsigned x, unsigned y,
                    unsigned width, unsigned height)
{
    const struct legacy_overlay *scene = context;
    Rect_t rect = {x, y, width, height};
    for (unsigned i = scene->start; i < scene->page->widget_count; ++i) {
        const struct ui_widget *widget = widget_at(scene->page, i);
        if ((widget->state & UI_HIDDEN) || (widget->owner && widget->owner != scene->owner)) continue;
        if (widget->is_text) {
            ui_draw_text(widget->text, widget->x, widget->y, &rect, pixels, width * 2);
        } else {
            const struct display_widget *resource = widget->resource;
            unsigned value = resource->value_source == DISPLAY_VALUE_FPS ? fps_value : widget->value;
            ad1x_display_compose_widget(pixels, x, y, width, height, resource,
                                        widget->x, widget->y, value);
        }
    }
}

#if UI_USE_TILE_MAP
static void compose_visible(void *context, uint8_t *pixels, unsigned x, unsigned y,
                            unsigned width, unsigned height)
{
    const struct legacy_overlay *scene = context;
    /* 仅 444 适配器使用此回调，坐标由 64×8 网格循环产生。 */
    if (width == 64 && height <= 8 && (x & 63u) == 0 && (y & 7u) == 0) {
        if (!(scene->rows[y / 8] & (1u << (x / 64)))) {
            return;
        }
    }
    compose(context, pixels, x, y, width, height);
}
#endif

void ui_refr(disp_drv_t *disp)
{
    if (!disp || disp->flushing || display_failed) return;
    struct ui_runtime_page *page = runtime_page(disp->disp_page);
    if (!page) return;
    int layer = UI_BACKGROUND_COUNT - 1;
    while (layer >= 0 && (!page->backgrounds[layer].resource ||
                         (page->backgrounds[layer].state & UI_HIDDEN))) --layer;
    if (layer < 0) return;
    const struct ui_background *background = &page->backgrounds[layer];

    u32 now = display_port_ticks();
    u32 elapsed = now - fps_start;
    if (elapsed >= 100) {
        fps_value = fps_frames * 100u / elapsed;
        fps_frames = 0;
        fps_start = now;
    }
    unsigned first_overlay = q55_overlay_start(page, layer + 1);
    struct legacy_overlay scene = {.page = page, .owner = layer + 1, .start = first_overlay};
    display_overlay_fn overlay = NULL;
    if (first_overlay < page->widget_count) {
#if UI_USE_TILE_MAP
        prepare_overlay_map(&scene);
        overlay = compose_visible;
#else
        overlay = compose;
#endif
    }
#if AD1X_DISPLAY_TIMING
    u32 start = display_port_ticks_2ms();
#endif
    disp->flushing = 1;
    int status;
    if (first_overlay > 0) {
        /* 全屏控件解码一次，之后叠加电池、文字等上层控件。 */
        const struct ui_widget *widget = widget_at(page, first_overlay - 1);
        status = ad1x_display_draw_q55_widget(widget->resource, widget->value, overlay, &scene);
    } else {
        status = ad1x_display_draw_with_overlay(background->resource, background->frame, overlay, &scene);
    }
    disp->flushing = 0;
    if (status != 0) {
        display_failed = true;
        return;
    }
    if (disp == &display && presented_page != page) {
        release_page(presented_page);
        presented_page = page;
    }
    ++fps_frames;
#if AD1X_DISPLAY_TIMING
    elapsed = display_port_ticks_2ms() - start;
    if (elapsed > peak_ticks) peak_ticks = elapsed;
    if (++timed_frames == 32) {
        unsigned frame_ms = (peak_ticks + 1) * 2;
        display_port_report_timing(frame_ms, 1000u / frame_ms);
        timed_frames = 0;
        peak_ticks = 0;
    }
#endif
}

#endif
