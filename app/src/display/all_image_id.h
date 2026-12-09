#ifndef AD1X_ALL_IMAGE_ID_H
#define AD1X_ALL_IMAGE_ID_H

/* UI 工具保留的标准页面 ID，可直接用于 UI 切页消息。 */
#define DISPLAY_PAGE_POWER_ON     0x00000401
#define DISPLAY_PAGE_MAIN         0x00040400
#define DISPLAY_PAGE_PUFF_MOMENT  0x00060400
#define DISPLAY_PAGE_TURBO_ON     0x00060401
#define DISPLAY_PAGE_POWER_OFF    0x00080400
#define DISPLAY_PAGE_ERROR        0x000A0400

/* 导入工具将当前资源中使用的页面和控件宏写入各编码的资源索引。 */
#include "display_assets.h"

#endif
