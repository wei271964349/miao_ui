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

/* JPEG Huffman 快速查表。模式 2 启用查表，8 位表约占 1.5 KiB。 */
#ifndef JD_FASTDECODE
#define JD_FASTDECODE 2
#endif
#ifndef JD_HUFF_BITS
#define JD_HUFF_BITS 8
#endif

/* 串口 UI 调用记录。与 IO 打点开关独立。 */
#ifndef UI_API_TRACE_ENABLE
#define UI_API_TRACE_ENABLE 1 /* UI 刷新调用按秒汇总，便于看清执行顺序。 */
#endif

/*
 * AD15N 逻辑分析仪打点总开关。0：关闭（默认），不配置或翻转打点引脚。
 * 1：开启。PA0 标记整帧刷新，PA1 标记图片解码，PA5 标记 DMA 等待和提交。
 * PA3 用于 clk_output_sel() 的调试时钟输出，也受这个开关控制。
 */
#ifndef DISPLAY_PROFILE_ENABLE
#define DISPLAY_PROFILE_ENABLE 0
#endif

/* 串口整帧耗时统计。与 IO 打点开关独立。 */
#ifndef AD1X_DISPLAY_TIMING
#if defined(CPU_SH55)
#define AD1X_DISPLAY_TIMING 1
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
