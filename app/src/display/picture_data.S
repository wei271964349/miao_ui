/* Resource selection supports the enhanced Q55 J444 pack. */
#include "display_config.h"
#if AD1X_DISPLAY_ONLY
#include "display_assets.h"
    .section .rodata.ad1x_pictures,"a",@progbits
    .balign 4
    .global ad1x_picture_data
    .type ad1x_picture_data,@object
ad1x_picture_data:
    .incbin DISPLAY_PICTURE_BINARY
    .size ad1x_picture_data, . - ad1x_picture_data
    .global ad1x_picture_data_end
ad1x_picture_data_end:
    .global ad1x_picture_codec
    .set ad1x_picture_codec, DISPLAY_SELECTED_CODEC
#if DISPLAY_SELECTED_CODEC == DISPLAY_CODEC_JPEG
    .global ad1x_jpeg_quality
    .set ad1x_jpeg_quality, AD1X_DISPLAY_JPEG_QUALITY
    .global ad1x_jpeg_lcd_mcus
    .set ad1x_jpeg_lcd_mcus, AD1X_DISPLAY_JPEG_LCD_MCUS
#endif

    .section .rodata.ad1x_widgets,"a",@progbits
    .balign 4
    .global ad1x_widget_data
ad1x_widget_data:
    .incbin DISPLAY_WIDGET_BINARY
    .global ad1x_widget_data_end
ad1x_widget_data_end:
#endif
