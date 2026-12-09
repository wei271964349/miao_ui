#ifndef V191_UI_CHARGE_H
#define V191_UI_CHARGE_H

#include "typedef.h"

/* Product code can override these board-specific status readers. */
u8 get_charging_flag(void);
u32 get_battery_percent_for_disp(void);

#endif
