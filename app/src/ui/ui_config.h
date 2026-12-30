#ifndef V191_UI_CONFIG_H
#define V191_UI_CONFIG_H

/* UI 模式。AD15N voice_toy 默认运行显示应用，并使用旧 SDK 的 UI 接口。 */
#ifndef AD1X_DISPLAY_ONLY
#if defined(D_APP_TOY) && defined(CPU_SH55)
#define AD1X_DISPLAY_ONLY 1
#else
#define AD1X_DISPLAY_ONLY 0
#endif
#endif

#ifndef AD1X_DISPLAY_LEGACY_UI
#if AD1X_DISPLAY_ONLY && defined(D_APP_TOY) && defined(CPU_SH55)
#define AD1X_DISPLAY_LEGACY_UI 1
#else
#define AD1X_DISPLAY_LEGACY_UI 0
#endif
#endif

/* 刷新目标。旧 UI 使用 UI_REFRESH_HZ，V191 原 UI 任务使用 AD1X_DISPLAY_FPS。 */
#ifndef UI_REFRESH_HZ
#define UI_REFRESH_HZ 30
#endif
#ifndef AD1X_DISPLAY_FPS
#define AD1X_DISPLAY_FPS 40
#endif

/* 图片压缩。把 UI_PICTURE_CODEC 改为下列编码之一，工程会选用对应资源。 */
#ifndef UI_PICTURE_CODEC
#define UI_PICTURE_CODEC DISPLAY_CODEC_JPEG
#endif

/* JPEG 画质可设为 35、55 或 70，选择 JPEG 时生效。 */
#ifndef AD1X_DISPLAY_JPEG_QUALITY
#if defined(CPU_SH55)
#define AD1X_DISPLAY_JPEG_QUALITY 55
#else
#define AD1X_DISPLAY_JPEG_QUALITY 70
#endif
#endif

/* 送屏 SPI 目标时钟，单位 Hz。实际频率由 SPI 分频决定。 */
#ifndef DISPLAY_SPI_HZ
#if defined(CPU_SH55)
#define DISPLAY_SPI_HZ 48000000u
#else
#define DISPLAY_SPI_HZ 24000000u
#endif
#endif

/* Q55 默认使用增强 444；设为 0 恢复原 420 资源和静态库。 */
#ifndef AD1X_DISPLAY_JPEG_444
#if defined(CPU_SH55) && AD1X_DISPLAY_JPEG_QUALITY == 55
#define AD1X_DISPLAY_JPEG_444 1
#else
#define AD1X_DISPLAY_JPEG_444 0
#endif
#endif

/* JPEG 加速。AD15 默认合并两个 MCU 传输，并使用 PI32 汇编 IDCT。 */
#ifndef AD1X_DISPLAY_JPEG_LCD_MCUS
#if defined(CPU_SH55)
#define AD1X_DISPLAY_JPEG_LCD_MCUS 2
#else
#define AD1X_DISPLAY_JPEG_LCD_MCUS 1
#endif
#endif
#ifndef AD1X_DISPLAY_JPEG_IDCT_ASM
#define AD1X_DISPLAY_JPEG_IDCT_ASM 1
#endif

/* 444 通用颜色优化：RAM 限幅表增加 1024 B；单色度快路径增加少量 RAM 代码。
 * RAM 紧张或做 A/B 时可单独关闭，不改变输出像素和编码格式。 */
#ifndef AD1X_DISPLAY_JPEG_CLIP_LUT
#define AD1X_DISPLAY_JPEG_CLIP_LUT 0
#endif
/* 3 个 10 位色彩通道合并限幅，常规 8 位像素直接打包，零查表 RAM。 */
#ifndef AD1X_DISPLAY_JPEG_PACKED_CLIP
#define AD1X_DISPLAY_JPEG_PACKED_CLIP (!AD1X_DISPLAY_JPEG_CLIP_LUT)
#endif
/* 通用路径及双恒定色度路径的成对 RGB565 DMA 写入。 */
#ifndef AD1X_DISPLAY_JPEG_PAIR_WRITE
#define AD1X_DISPLAY_JPEG_PAIR_WRITE 1
#endif
#ifndef AD1X_DISPLAY_JPEG_SINGLE_CHROMA
#define AD1X_DISPLAY_JPEG_SINGLE_CHROMA 1
#endif

/* V191 全帧测试。0 正常播放，1 固定帧旧算法 A，2 固定帧新算法 B。 */
#ifndef AD1X_J444_TEST_MODE
#define AD1X_J444_TEST_MODE 0
#endif
#if AD1X_J444_TEST_MODE < 0 || AD1X_J444_TEST_MODE > 2
#error Invalid AD1X_J444_TEST_MODE
#endif
#ifndef AD1X_J444_SPARSE
#define AD1X_J444_SPARSE (AD1X_J444_TEST_MODE != 1)
#endif
#ifndef AD1X_J444_HUFF_FAST
#define AD1X_J444_HUFF_FAST (AD1X_J444_TEST_MODE != 1)
#endif
#ifndef AD1X_J444_DIRECT
#define AD1X_J444_DIRECT (AD1X_J444_TEST_MODE != 1)
#endif
#ifndef AD1X_J444_RGB_ASM
#define AD1X_J444_RGB_ASM (AD1X_J444_TEST_MODE != 1)
#endif

/* 全帧转换和合成可分别回退到上一版。 */
#ifndef AD1X_J444_PAIR_RGB
#define AD1X_J444_PAIR_RGB (AD1X_J444_TEST_MODE != 1)
#endif
#ifndef AD1X_J444_FAST_OVERLAY
#define AD1X_J444_FAST_OVERLAY (AD1X_J444_TEST_MODE != 1)
#endif

/* 仅作用于增强 444。设为 0 可逐项恢复上一版。 */
#ifndef AD1X_J444_LANES
#define AD1X_J444_LANES AD1X_J444_PAIR_RGB
#endif
#ifndef AD1X_J444_OVERLAY_MAP
#define AD1X_J444_OVERLAY_MAP AD1X_J444_FAST_OVERLAY
#endif
#ifndef AD1X_J444_AXIS_IDCT
#define AD1X_J444_AXIS_IDCT AD1X_J444_SPARSE
#endif
#ifndef AD1X_J444_DC_FAST
#define AD1X_J444_DC_FAST AD1X_J444_HUFF_FAST
#endif

/* V191 Q55 444 性能开关，可分别关掉复测。 */
#ifndef AD1X_J444_PI32_COLOR
#define AD1X_J444_PI32_COLOR AD1X_J444_RGB_ASM
#endif
#ifndef AD1X_J444_AC_CURSOR
#define AD1X_J444_AC_CURSOR AD1X_J444_HUFF_FAST
#endif
#ifndef AD1X_J444_LAZY_CLEAR
#define AD1X_J444_LAZY_CLEAR AD1X_J444_SPARSE
#endif
#ifndef AD1X_J444_REUSE_HEADER
#define AD1X_J444_REUSE_HEADER AD1X_J444_DIRECT
#endif
#ifndef AD1X_J444_DMA_READY
#define AD1X_J444_DMA_READY (AD1X_J444_TEST_MODE != 1)
#endif

/* Q55 444 小工作池及页内控件预留。置 0 恢复原静态容量。 */
#ifndef AD1X_J444_COMPACT_RAM
#define AD1X_J444_COMPACT_RAM 1
#endif

/* JPEG Huffman 快速查表。模式 2 启用查表，8 位表约占 1.5 KiB。 */
#ifndef JD_FASTDECODE
#define JD_FASTDECODE 2
#endif
#ifndef JD_HUFF_BITS
#define JD_HUFF_BITS 8
#endif

/* 串口 UI 调用记录。与 IO 打点开关独立。 */
#ifndef UI_API_TRACE_ENABLE
/* 正常播放保留屏幕 FPS 与 GPIO，避免周期串口输出占用帧间时间。 */
#define UI_API_TRACE_ENABLE (!(AD1X_DISPLAY_LEGACY_UI && AD1X_DISPLAY_JPEG_444 && AD1X_DISPLAY_JPEG_QUALITY == 55 && UI_PICTURE_CODEC == DISPLAY_CODEC_JPEG))
#endif

/*
 * AD15N 逻辑分析仪打点总开关。0：关闭（默认），不配置或翻转打点引脚。
 * 1：开启。PA0 标记整帧刷新，PA1 标记图片解码，PA5 标记 DMA 等待和提交。
 * PA3 用于 clk_output_sel() 的调试时钟输出，也受这个开关控制。
 */
/* 临时 444 全帧性能诊断。关闭此宏恢复无打点的产品路径。
 * PA0/PA1: 00=帧间, 10=熵解码/准备, 11=IDCT/DC, 01=转换/合成/发送。
 * 细分 PA0/PA1/PA5：010 颜色及回调，111 控件合成，011 DMA 等待及提交（含末次排空）。 */
#ifndef AD1X_DISPLAY_JPEG_PROFILE_STAGES
#if defined(CPU_SH55)
#define AD1X_DISPLAY_JPEG_PROFILE_STAGES (AD1X_DISPLAY_JPEG_444 && AD1X_DISPLAY_JPEG_QUALITY == 55 && UI_PICTURE_CODEC == DISPLAY_CODEC_JPEG)
#else
#define AD1X_DISPLAY_JPEG_PROFILE_STAGES 0
#endif
#endif
#ifndef DISPLAY_PROFILE_ENABLE
#define DISPLAY_PROFILE_ENABLE AD1X_DISPLAY_JPEG_PROFILE_STAGES
#endif

/* 串口整帧耗时统计。与 IO 打点开关独立。 */
#ifndef AD1X_DISPLAY_TIMING
#if defined(CPU_SH55)
#define AD1X_DISPLAY_TIMING (!(AD1X_DISPLAY_LEGACY_UI && AD1X_DISPLAY_JPEG_444 && AD1X_DISPLAY_JPEG_QUALITY == 55 && UI_PICTURE_CODEC == DISPLAY_CODEC_JPEG))
#else
#define AD1X_DISPLAY_TIMING 0
#endif
#endif

/* 仅选择 PA1 的测量范围。IO 打点仍由 DISPLAY_PROFILE_ENABLE 控制。 */
#ifndef AD1X_DISPLAY_JPEG_PROFILE_MCU_LOAD
#define AD1X_DISPLAY_JPEG_PROFILE_MCU_LOAD 0
#endif

/* V191 原 UI 任务的触摸消息开关。 */
#ifndef AD1X_DISPLAY_TOUCH
#define AD1X_DISPLAY_TOUCH 0
#endif

/* 资源索引使用的编码编号。选择编码时修改上面的 UI_PICTURE_CODEC。 */
#define DISPLAY_CODEC_HUFF565    1
#define DISPLAY_CODEC_FAST565    2
#define DISPLAY_CODEC_DEFLATE    3
#define DISPLAY_CODEC_PREDICT565 4
#define DISPLAY_CODEC_WEBP       5
#define DISPLAY_CODEC_JPEG       6
#define DISPLAY_CODEC_INDEXED256 7
#define DISPLAY_CODEC_INDEXED128 8

#endif
