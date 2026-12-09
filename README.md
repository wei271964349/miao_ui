# AD15N SDK · UI 快速上手

本文适合已熟悉 AD15 开发的客户，介绍如何换图、导入布局和接入页面切换。使用仓库根目录的 [AD15N_voice_toy.cbp](AD15N_voice_toy.cbp)。

## 1. 编辑页面并导入 SDK

1. 从[阿里云盘下载喵 UI 工具（Miao_ui_editor.exe）](https://www.alipan.com/s/6vfk2xTiA3P)。打开工具，按 **F1** 可看编辑指南。
2. 在 **场景页面** 选择「开机」或「主界面」。默认工程用 **320×172 横屏**。用 **背景图片** 设置静态底图，或用 **设置动画** 导入一组同尺寸图片。帧文件按播放顺序编号，例如 `frame_0001.png`、`frame_0002.png`。
3. 添加图片、文字或数字控件，用画布或右侧坐标调整位置。确认图层和默认显隐，逐页预览并保存 UI 项目。
4. 压缩算法选 **JPG Q55（空间优先）**，点 **导出整个项目**。再点 **导入固件 SDK**，先选刚导出的目录，再选含 `AD15N_voice_toy.cbp` 的目录。导入会替换当前编码的资源包，想保留的页面一起导出。完成后重新编译。

## 2. 找到页面和控件 ID

默认 JPG Q55 的 ID 在 [picture_index.h](app/src/display/resources/jpeg_q55/picture_index.h) 顶部。重新导入后，以新生成的宏为准。业务源码可通过 `app/src/ui/all_image_id.h` 使用这些宏。

| ID 类型 | 示例 | 用途 |
| --- | --- | --- |
| 页面 ID | `UI_PAGE_POWER_ON`、`UI_PAGE_MAIN` | 标识开机页和主页。 |
| 背景资源 ID | `UI_BACKGROUND_MAIN` | 标识该页的背景素材。 |
| 控件 ID | `UI_MAIN_TEXT_01`、`UI_MAIN_IMAGE_01` | 按 ID 操作某个文字或图片控件。数字控件用导出文件中的数字宏。 |

## 3. 修改页面显示和切换

上电后，UI 任务处理 `MSG_UI_POWERON`，进入 `ui_page_power_on()` 播放开机动画。开机末帧刷出后，示例发送 `MSG_UI_MAIN` 切到主页，主页动画循环播放。

- **改开机或主页的内容**：在 [ui_api.c](app/src/ui/ui_api.c) 找 `ui_page_power_on()` 或 `ui_page_main()`。按顺序设置背景帧、更新本页控件、最后调用 `ui_refr()` 刷屏。
- **改开机播完后的动作**：在 `ui_page_power_on()` 末尾，修改 `post_msg(1, MSG_UI_MAIN)` 发送的消息。业务消息和页面的对应关系在 [ui_main.c](app/src/ui/ui_main.c) 的 `ui_main_msg_deal()`。
- **显示自己新增的页面**：在编辑器新增、导出并导入页面。在 UI 消息处理函数中调用 `ui_show_resource_page(页面ID)`，传入本次导出的页面宏，例如 `UI_PAGE_001`。打开后由 `ui_page_custom()` 刷新。需要单独处理页面业务时，可参考 `ui_page_power_on()` 编写该页的显示函数。

常用控件操作放在 `ui_refr()` 之前，传入当前页的 `page` 和实际导出的控件 ID：

| 操作 | 接口 |
| --- | --- |
| 选择图片的某一帧，从 0 开始 | `ui_obj_img_set_src(page, image_id, frame)` |
| 隐藏或显示控件 | `ui_set_img_hidden(page, widget_id, true)` 隐藏，`false` 显示 |
| 更新数字 | `ui_number_set(page, number_id, value)` |

上板先确认开机动画能播完并切到主页，再检查主页是否循环、图标和文字位置是否与预览一致。
