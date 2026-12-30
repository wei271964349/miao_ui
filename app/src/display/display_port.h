#ifndef AD1X_DISPLAY_PORT_H
#define AD1X_DISPLAY_PORT_H

#include <stddef.h>
#include <stdint.h>

enum display_profile {
    DISPLAY_PROFILE_FRAME,
    DISPLAY_PROFILE_DECODE,
    DISPLAY_PROFILE_DMA,
    DISPLAY_PROFILE_COMPOSE,
};

int display_port_open(void);
void display_port_select(int active);
void display_port_data(int is_data);
int display_port_reset(int high);  /* Returns 0 if no hardware reset is wired. */
void display_port_backlight(int enabled);
void display_port_power(int enabled);
int display_port_write(uint8_t byte);
int display_port_dma_submit(uint8_t *data, unsigned bytes);
int display_port_dma_wait(void);
void display_port_delay_ms(unsigned ms);
uint32_t display_port_ticks(void); /* One tick is 10 ms. */
uint32_t display_port_ticks_2ms(void);
void display_port_report_timing(unsigned frame_ms, unsigned max_fps);
void display_port_watchdog(void);
void display_port_profile(enum display_profile signal, int high);
void display_port_error(const char *message);

#endif
