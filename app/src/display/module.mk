AD1X_DISPLAY_DIR := app/src/display
AD1X_DISPLAY_HOT := display.c
c_SRC_FILES += $(addprefix $(AD1X_DISPLAY_DIR)/,display.c display_port.c gc9307.c ui_task.c ui_codec_resource.c)
S_SRC_FILES += $(AD1X_DISPLAY_DIR)/picture_data.S

# AD15 使用已构建的库，主工程不再编译图片算法源码。
ifneq ($(findstring -DCPU_SH55=1,$(DEFINES)),)
LIBS += include_lib/liba/ARCH/pi32_lto/xw_ui_lib.a
else
XW_UI_SRC := ../../../ui_lib/src
c_SRC_FILES += $(XW_UI_SRC)/jpeg444_draw.c
INCLUDES += -I../../../ui_lib/include -I$(AD1X_DISPLAY_DIR)
c_SRC_FILES += $(addprefix $(XW_UI_SRC)/,ui_huff565.c ui_fast565.c ui_deflate.c ui_webp.c ui_jpeg.c ui_indexed.c tjpgd/tjpgd.c uzlib/tinflate.c uzlib/crc32.c uzlib/adler32.c)
S_SRC_FILES += $(XW_UI_SRC)/tjpgd/idct_pi32.S
$(addprefix $(BUILD_DIR)/$(XW_UI_SRC)/,jpeg444_draw.c.o ui_huff565.c.o ui_fast565.c.o ui_deflate.c.o ui_webp.c.o ui_jpeg.c.o ui_indexed.c.o tjpgd/tjpgd.c.o uzlib/tinflate.c.o): CFLAGS += -O2
endif
