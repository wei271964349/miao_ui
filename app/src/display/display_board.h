#ifndef AD1X_DISPLAY_BOARD_H
#define AD1X_DISPLAY_BOARD_H

#include "../ui/ui_config.h"
#include "gpio.h"
#include "spi1.h"

#define DISPLAY_PIN_UNUSED (-1)
#define DISPLAY_POWER_PIN DISPLAY_PIN_UNUSED
#define DISPLAY_BACKLIGHT_PIN DISPLAY_PIN_UNUSED

#if defined(CPU_SH55) /* AD15N: tested GC9307 wiring, SPI1 group B. */
#define DISPLAY_SPI_PORTS SPI1_GROUPB_IO
#define DISPLAY_CS_PIN IO_PORTA_11
#define DISPLAY_DC_PIN IO_PORTA_13
#define DISPLAY_RESET_PIN IO_PORTA_12
#undef DISPLAY_POWER_PIN
#define DISPLAY_POWER_PIN IO_PORTB_01
#undef DISPLAY_BACKLIGHT_PIN
#define DISPLAY_BACKLIGHT_PIN IO_PORTA_10
#elif defined(CPU_SH54) /* AD14N: SPI1 group B. */
#define DISPLAY_SPI_PORTS SPI1_GROUPB_IO
#define DISPLAY_CS_PIN IO_PORTA_05
#define DISPLAY_DC_PIN IO_PORTA_04
#define DISPLAY_RESET_PIN IO_PORTA_06
#elif defined(CPU_SH57) /* AD17N: SPI1 crossbar. */
#define DISPLAY_SPI_PORTS IO_PORTA_01, IO_PORTA_02, 0xff, 0xff, 0xff
#define DISPLAY_CS_PIN IO_PORTA_05
#define DISPLAY_DC_PIN IO_PORTA_03
#define DISPLAY_RESET_PIN IO_PORTA_06
#elif defined(CPU_CH58) /* AD18N: SPI1 crossbar. */
#define DISPLAY_SPI_PORTS IO_PORTA_09, IO_PORTA_10, 0xff, 0xff, 0xff
#define DISPLAY_CS_PIN IO_PORTA_12
#define DISPLAY_DC_PIN IO_PORTA_11
#define DISPLAY_RESET_PIN IO_PORTA_07
#else
#error Set the board pins and SPI configuration for this chip
#endif
#endif
