#ifndef V191_UI_LED_H
#define V191_UI_LED_H

#include "typedef.h"

enum { LED_ALL_FLASH = 3 };
void led_change_mode(u8 mode, u8 flash_times);

#endif
