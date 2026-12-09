/*
 * @file       all_image_id.h
 * @author     jieli
 * @date       2024-8-8
 * @copyright  Copyright (c) 2024 jieli technology, Inc. All rights reserved.
 * @tools      V1.2.0_1 2024-04-12 18:35:41
 */
#ifndef __PRIVATE_ALL_IMAGE_ID_H__
#define __PRIVATE_ALL_IMAGE_ID_H__

/* Import selected image and widget symbols. Standard IDs remain available for absent scenes. */
#include "../display/display_assets.h"

#ifndef POWER_ON_PIC
#define POWER_ON_PIC		0x00000401
#endif
#ifndef CHARGE_PIC
#define CHARGE_PIC		0x00020400
#endif
#ifndef BACKGROUND_PIC
#define BACKGROUND_PIC		0x00040400
#endif
#ifndef BAT_PERCENT_PIC1
#define BAT_PERCENT_PIC1		0x00040C01
#endif
#ifndef BAT_PERCENT_PIC2
#define BAT_PERCENT_PIC2		0x00040C02
#endif
#ifndef BAT_PERCENT_PIC3
#define BAT_PERCENT_PIC3		0x00040C03
#endif
#ifndef OIL_PERCENT_PIC1
#define OIL_PERCENT_PIC1		0x00040C04
#endif
#ifndef OIL_PERCENT_PIC2
#define OIL_PERCENT_PIC2		0x00040C05
#endif
#ifndef OIL_PERCENT_PIC3
#define OIL_PERCENT_PIC3		0x00040C06
#endif
#ifndef PUFF_MOMENT_PIC
#define PUFF_MOMENT_PIC		0x00060400
#endif
#ifndef TURBO_ON_PIC
#define TURBO_ON_PIC		0x00060401
#endif



#ifndef POWER_OFF_PIC
#define POWER_OFF_PIC 0x00080400
#endif
#ifndef ERROR_PIC
#define ERROR_PIC 0x000A0400
#endif


#ifndef UI_NUMBER_BACKGROUND_PIC_BATTERY
#define UI_NUMBER_BACKGROUND_PIC_BATTERY 0x00E10C03
#endif
#ifndef UI_NUMBER_BACKGROUND_PIC_OIL
#define UI_NUMBER_BACKGROUND_PIC_OIL 0x00E10C08
#endif
#ifndef UI_NUMBER_POWER_ON_PIC_BATTERY
#define UI_NUMBER_POWER_ON_PIC_BATTERY 0x00E00C03
#endif
#ifndef UI_NUMBER_POWER_ON_PIC_OIL
#define UI_NUMBER_POWER_ON_PIC_OIL 0x00E00C08
#endif

#endif