#ifndef V191_UI_LOG_H
#define V191_UI_LOG_H

#include "log.h"

/* 串口日志显式以 \r\n 结尾，保证下一条从左边开始。 */
#define UI_LOG_INFO(format, ...)                             \
    do {                                                      \
        if (LOG_IS_ENABLE(LOG_INFO)) {                        \
            log_print("[Info] " LOG_TAG format, ##__VA_ARGS__); \
        }                                                     \
    } while (0)

#define UI_LOG_ERROR(format, ...)                             \
    do {                                                      \
        if (LOG_IS_ENABLE(LOG_ERROR)) {                       \
            log_print("<Error> " LOG_TAG format, ##__VA_ARGS__); \
        }                                                     \
    } while (0)

#endif
