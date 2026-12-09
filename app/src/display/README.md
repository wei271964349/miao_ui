# AD1X voice_toy 图片显示

默认 AD15N 主工程的页面切换、图片布局和文字显示从 `app/src/ui` 入手，见 [默认 AD15N 工程的 UI 入口](../../../../doc/ad15n/AD15N_UI开发入门.md#6-默认-ad15n-工程的-ui-入口)。下文的 `MSG_UI_SHOW_PAGE` 等消息对应 `AD1X_DISPLAY_LEGACY_UI=0` 时使用的备用显示任务。

AD15N 主工程默认使用 JPEG Q55，目标刷新率为 30 帧/秒。默认的 Big Buck Bunny 测试资源为 320×172，共 1,000 帧。开机页播 30 帧后切入主界面，主界面循环播放 970 帧。主界面仍显示右上角 FPS。其他编码使用 210 帧的短版对照资源，见[可编辑的短版演示项目](../../../../../../examples/BigBuckBunny.ad15proj)和[动画素材授权](../../../../../../ASSETS_LICENSE.md)。分条解码器采用 4 行双缓冲 DMA，整帧共 43 块。

默认资源在 `picture_index.h` 中指定固定署名底栏。两页共用 `widgets.bin` 中的不透明 RGB565 底栏，首帧送屏，后续只送上方 144 行。图片区每帧仍用 JPEG 解码。运行时控件应放在底栏上方。直接用调试接口刷整帧后，再按页刷新会重画底栏。

HUFF565 和 FAST565 使用 5,120 字节推屏缓冲。DEFLATE 另留 640 字节保存参考行。显示模式在链接时去掉文件系统和存储设备注册表，AD15 的板级电源和唤醒初始化继续执行。

## 编解码选择

在 `app/src/ui/ui_config.h` 中设置 `UI_PICTURE_CODEC` 并重新构建。可选择 JPEG、HUFF565、FAST565、DEFLATE、PREDICT565、WebP、256 色索引或 128 色索引，具体宏值见同一文件。`display_config.h` 根据所选编码导出 `AD1X_DISPLAY_USE_*` 开关，`ui_lib.h` 只声明该编码的解码接口。固件只链接选中的解码器和资源。

## AD15N 图片解码静态库

AD15N 主工程通过 `ui_lib.h` 调用 `include_lib/liba/ARCH/pi32_lto/xw_ui_lib.a` 中的解码器。私有库工程位于工作区 `ui_lib/xw_ui_lib.cbp`，Compiler 与主工程同为 `pi32_lto_compiler`。构建、配置和安装步骤见 [ui_lib 说明](../../../../../../ui_lib/README.md)。

`ui_codec_resource.c` 为 HUFF565/PREDICT565 提供当前资源码表，换图后重新链接固件即可。JPEG 底层配置由 `xw_ui_abi.h` 校验，改动缓冲和查表参数后须同时重编并安装库。上层页面、控件和屏幕驱动仍在 SDK 中。

## 工程与接口

- `display.c` 负责页面资源查找、全屏图片解码、4 行缓冲内的控件合成和 DMA。
- `ui_task.c` 是 `toy_main.c` 的 `TOY_UI` 模式入口。在该循环中处理消息、播放动画和刷屏。
- `gc9307.c` 负责面板复位、初始化和窗口命令。
- `display_port.c` 适配公版 SDK 的 GPIO、SPI DMA 和时基，`display_board.h` 集中配置各芯片接线。
- `AD1X_DISPLAY_ONLY` 为 1 时，`voice_toy` 进入图片显示，SPI1 给 LCD 使用。设为 0 并重新构建后进入公版玩具应用。

AD14N、AD17N 和 AD18N 默认使用原玩具应用。测试显示时，在对应 voice_toy 工程的编译宏里加 `AD1X_DISPLAY_ONLY=1`，然后 Clean/Rebuild。Makefile 下用 `EXT_CFLAGS=-DAD1X_DISPLAY_ONLY=1`，并为显示模式单独指定 `BUILD_DIR`。三个板级配置的 LCD SPI 目标上限为 24 MHz，按各芯片实际 LSB 取分频。

## UI 消息

页面切换、背景播放和小控件显隐的流程图见 [AD15N UI 开发入门](../../../../doc/ad15n/AD15N_UI开发入门.md#页面切换流程)。

业务代码引入 `msg.h` 和 `display/all_image_id.h` 后，用 SDK 的 `post_msg` 向 UI 任务提交操作。标准页面使用 `DISPLAY_PAGE_*` 宏。通过同一个头文件也能使用从 UI 工具导入的页面和控件宏。需要先配置页面再显示时，按下面的顺序发送消息。

```c
post_msg(2, MSG_UI_SELECT_PAGE, DISPLAY_PAGE_MAIN);
post_msg(4, MSG_UI_SET_WIDGET_POS, icon_id, 24, 16);
post_msg(3, MSG_UI_SET_NUMBER, number_widget_id, 42);
post_msg(4, MSG_UI_SET_WIDGET_RANGE, icon_id, 0, 2);
post_msg(3, MSG_UI_PLAY_RANGE, 5, 20);
```

`MSG_UI_SELECT_PAGE` 恢复所选页的控件初始状态，屏幕保留原画面。`MSG_UI_PLAY_RANGE` 提交页面，并单次播放从第 5 帧到第 20 帧的背景，包含首尾帧。图片控件播放自己的第 0～2 帧，动画共用 40 FPS 的整帧刷新。只需提交静态画面时，用 `post_msg(1, MSG_UI_REFRESH)`。所有帧号从 0 开始，位置是控件左上角，控件整体须留在屏幕内。

指定区间的末帧刷完后，业务可以实现 `ui_task.h` 中的 `ad1x_ui_on_animation_end(page_id, target_id)`，通过消息切页或继续下一段。`target_id` 为 `UI_ANIMATION_BACKGROUND` 时表示背景，否则为图片控件 ID。默认保持末帧。回调在 UI 任务内执行，业务只需提交下一步消息。直接切页会结束上一页尚未完成的播放。

页面宏对应 UI EXE 导出的 `pages.json` 中的 `resource_id`。当前测试包的主页可用 `DISPLAY_PAGE_MAIN` 或导出宏 `BACKGROUND_PIC` 切换。导入关机页后，可用 `post_msg(2, MSG_UI_SHOW_PAGE, DISPLAY_PAGE_POWER_OFF)` 切换并按页面配置播放。控件消息作用于当前所选页面。由同一个业务入口按顺序发送整组消息，并检查每次返回值。队列满时 `post_msg` 返回 `MSG_BUF_NOT_ENOUGH`，等下一轮补发该条及后续消息。

主页右上角的数字控件由固件填入当前帧率，可通过资源索引导出的 `UI_NUMBER_BACKGROUND_PIC_NUMBER_1` 操作。默认 Q55 的底部署名来自资源包中的固定底栏，短版编辑器项目仍可编辑原始文字控件。

```c
post_msg(2, MSG_UI_SHOW_PAGE, DISPLAY_PAGE_MAIN);
post_msg(3, MSG_UI_SET_VISIBLE, UI_NUMBER_BACKGROUND_PIC_NUMBER_1, 0);
```

在编辑器选中控件并勾选「默认隐藏」可设置该控件每次进入页面时的初始状态。导出后重新导入资源，生成的控件配置用 `initial_hidden` 保存该状态。隐藏的控件仍可按 ID 更新和显示，隐藏期间跳过绘制和触摸命中。旧资源缺省为可见。

页面和控件描述放在 Flash。当前页最多 32 个控件，控件状态和动画末帧表共占 320 B RAM。

## UI 触摸事件

`display_config.h` 中的 `AD1X_DISPLAY_TOUCH` 默认为 0。设为 1 并重新构建后，UI 任务接收触摸消息。应用传入屏幕坐标，左上角为 (0, 0)，有效范围为 x 0–319、y 0–171。可用软件消息模拟点击，先切到主界面，再注入按下和抬起。

```c
#include "msg.h"
#include "display/all_image_id.h"
#include "display/ui_task.h"

post_msg(2, MSG_UI_SHOW_PAGE, DISPLAY_PAGE_MAIN);
post_msg(4, MSG_UI_TOUCH, UI_TOUCH_DOWN, 16, 16);
post_msg(4, MSG_UI_TOUCH, UI_TOUCH_UP,   16, 16);
```

在资源中给控件配置触摸动作后，应用可实现 `ad1x_ui_on_touch()` 来处理。回调在 UI 任务中执行，收到页面 ID、事件、坐标和控件动作 ID。按下、移动、抬起、取消均可处理。在同一有效控件区域按下并抬起时，还会收到一次 `UI_TOUCH_CLICK`。切页或触摸出界会取消当前触摸。也可以用 `post_msg(2, MSG_UI_TOUCH, UI_TOUCH_CANCEL)` 取消。

导入自定义素材时，可以在 `pages.json` 的对应页面中增加 `"touch_actions": {"0x00E10C01": 1}`。键是导出的控件资源 ID，值是动作 ID，0 表示该控件不响应触摸。动作 ID 65535 用于内置示例。

## 接线

| 芯片 | SCK | MOSI / LCDD0 | CS | DC / LCDD1 | RST | BL | 电源控制 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| AD15N | PA14 | PA15 | PA11 | PA13 | PA12 | PA10 | PB01，低有效 |
| AD14N | PA11 | PA12 | PA05 | PA04 | PA06 | 外部 | 外部 |
| AD17N | PA01 | PA02 | PA05 | PA03 | PA06 | 外部 | 外部 |
| AD18N | PA09 | PA10 | PA12 | PA11 | PA07 | 外部 | 外部 |

AD15 沿用已验证的旧工程接线。其他三款的引脚是软件默认值，按板卡引脚引出情况检查。两板共地，屏幕电源和背光可由屏板供电，RST 接屏幕单独引出的复位线。

AD15 的 IO 调试统一由 `ui_config.h` 中的 `DISPLAY_PROFILE_ENABLE` 控制，默认关闭。设为 1 后，PA0 标记整帧刷新，PA1 标记图片解码，PA5 标记 DMA 等待和提交。需要从 PA3 输出调试时钟时，再调用 `clk_output_sel()`。

AD15 默认开启 `AD1X_DISPLAY_TIMING`。调试串口从 PA04（TX）输出，参数为 1,000,000 baud、8N1，串口适配器与 AD15 共地。串口每 32 帧打印一次 `frame_est` 和 `max_fps_est`。计时覆盖解码、整帧 SPI 和最后一次 DMA 等待。估算取 32 帧中最慢的测量值，加一个 2 ms tick，再用 1,000 除以估算毫秒数并向下取整。

## AD15 烧录和换图

可以编译 `AD15N_voice_toy.cbp` 并使用其下载流程。离线构建时可运行 `make -f Makefile.ad15n_voice_toy all RUN_POST_SCRIPT=echo`，再从 SDK 根目录运行 `python tools/package_display_ad15.py`。输出在 `app/post_build/sh55/voice_toy/display_firmware`，运行其中的 `download.cmd` 通过官方工具下载。

AD15N 在启动代码之后以 4 KiB 对齐放置图片，图片在 `app.bin` 中固定从 `0xF00` 开始，后续程序代码从图片末尾的下一扇区开始。资源与烧录配置相同时，普通代码更新保持图片扇区不变。首次从旧 V191 链接布局切换时会重新写入移到新地址的图片，后续下载可沿用同一份图片资源。

换图时在编辑器选好算法，再运行 `python tools/import_display_pictures.py <导出资源目录>`。同次导出的 `all_image_data.h` 存图片字节，`all_image_id.h` 存 ID 和索引。导入器兼容旧版合在一起的文件。导入的页面和控件宏随对应算法的固件资源索引更新，业务统一包含 `display/all_image_id.h`。导入器读取 320×172 页面和所属控件，旧版单动画包默认读 `0x401`。可重复传入 `--slot` 指定若干页面，例如 `--slot 0x401 --slot 0x40400`。同一资源包使用同一种全屏图片算法。HUFF565 导出目录需要随附匹配的 `huff565_codebook.h`。旧 JLP/RLE 的全屏不透明 RGB565 帧导入时无损转为 DEFLATE。控件存放于独立的 `widgets.bin`，采用可按行读取的 RGB565 和可选透明度数据。

同时导入开机页和主界面时，默认开机页播一次并切到主界面。需要自定义流程时，可以在导出后的 `pages.json` 对对应页面设置 `play_mode` 为 `hold`、`once`、`loop` 或 `auto`，并为 `once` 页设置可选的 `next_page` 资源 ID。
