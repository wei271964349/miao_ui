#ifndef XW_UI_LIB_H
#define XW_UI_LIB_H

#include <stddef.h>
#include <stdint.h>
#include "display_config.h"

/* SDK 通过 UI_PICTURE_CODEC 选一种编码，头文件只声明该编码的解码接口。 */
#if AD1X_DISPLAY_ONLY
#if AD1X_DISPLAY_USE_HUFF565 || AD1X_DISPLAY_USE_PREDICT565

int ui_huff565_begin(const uint8_t *source, size_t size);
int ui_huff565_strip(uint8_t *output, unsigned bytes, int last);

#if AD1X_DISPLAY_USE_PREDICT565 || defined(XW_UI_LIB_BUILD)
/* PREDICT565 每解出 4 行后，用上一行恢复像素，再交给显示层。 */
void ui_predict565_restore(uint8_t *strip, uint8_t *previous_row, int first);
#endif

#elif AD1X_DISPLAY_USE_FAST565

int ui_fast565_begin(const uint8_t *source, size_t size);
int ui_fast565_strip(uint8_t *output, unsigned bytes, int last);

#elif AD1X_DISPLAY_USE_DEFLATE

int ui_deflate_begin(const uint8_t *source, size_t size);
int ui_deflate_rows(uint8_t *output, uint8_t *previous, unsigned row_bytes,
                    unsigned rows, int first, int last);

#elif AD1X_DISPLAY_USE_WEBP

int ui_webp_begin(const uint8_t *source, size_t size);
int ui_webp_strip(uint8_t *output, int last);

#elif AD1X_DISPLAY_USE_INDEXED

/* AD15 静态库中的 128 色版本有独立入口，保留原调色板 RAM 用量。 */
#if AD1X_DISPLAY_USE_INDEXED128 && (defined(CPU_SH55) || defined(XW_UI_LIB_BUILD))
#define ui_indexed_begin ui_indexed128_begin
#define ui_indexed_strip ui_indexed128_strip
#endif

int ui_indexed_begin(const uint8_t *source, size_t size);
/* output 必须能容纳 4 行 RGB565 数据，并按 4 字节对齐。 */
int ui_indexed_strip(uint8_t *output, int last);

#elif AD1X_DISPLAY_USE_JPEG

#if defined(CPU_SH55) && !defined(XW_UI_LIB_BUILD)
/* 固件的 JPEG 缓冲尺寸必须与安装的静态库一致。 */
#include "xw_ui_abi.h"
#endif

enum {
    UI_JPEG_MCU_WIDTH = 16,
    UI_JPEG_LCD_WIDTH = UI_JPEG_MCU_WIDTH * AD1X_DISPLAY_JPEG_LCD_MCUS,
    UI_JPEG_LCD_PIXELS = UI_JPEG_LCD_WIDTH * UI_JPEG_MCU_WIDTH,
};

/* 回调返回 0 时停止解码。像素指针只在本次回调期间有效。 */
typedef int (*ui_jpeg_output)(void *context, const uint16_t *pixels,
                              unsigned x, unsigned y, unsigned width, unsigned height);

/* 以本机字节序输出连续的 RGB565 像素。 */
int ui_jpeg_draw(const uint8_t *source, size_t size, ui_jpeg_output output, void *context);

/* 两个缓冲须按 4 字节对齐。以 LCD 字节序输出，回调应先等待上一次 DMA 完成。 */
int ui_jpeg_draw_lcd(const uint8_t *source, size_t size, uint16_t blocks[2][UI_JPEG_LCD_PIXELS],
                     ui_jpeg_output output, void *context);

/* J444/PAL8 完整帧，输出 64×8 区域，末行高度为 4。缓冲及回调约定同上。 */
int ui_jpeg444_draw_lcd(const uint8_t *source, size_t size,
                        uint16_t blocks[2][UI_JPEG_LCD_PIXELS],
                        ui_jpeg_output output, void *context);

#endif
#endif

#endif
