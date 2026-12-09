#include "display_config.h"
#if AD1X_DISPLAY_ONLY

#include "display.h"
#include "display_port.h"
#include "gc9307.h"

struct gc9307_register {
    uint8_t command;
    uint8_t count;
    uint8_t data[6];
};

/* Adjacent JPEG MCUs share the same row window. Pixel writes change the
 * cursor but preserve the programmed CASET/RASET bounds. */
static unsigned cached_first_y, cached_last_y;
static int cached_rows_valid;

/* GC9307 172x320, 90-degree rotation, RGB565, four-wire SPI. */
static const struct gc9307_register init_registers[] = {
    {0x36, 1, {0x28}},
    {0x3a, 1, {0x05}},
    {0x85, 1, {0xc0}},
    {0x86, 1, {0x98}},
    {0x87, 1, {0x28}},
    {0x89, 1, {0x33}},
    {0x8b, 1, {0x84}},
    {0x8d, 1, {0x3b}},
    {0x8e, 1, {0x0f}},
    {0x8f, 1, {0x70}},
    {0xe8, 2, {0x01, 0x72}},
    {0xec, 3, {0x57, 0x07, 0xff}},
    {0xed, 2, {0x18, 0x09}},
    {0xc9, 1, {0x10}},
    {0xff, 1, {0x61}},
    {0x99, 1, {0x3a}},
    {0x9d, 1, {0x43}},
    {0x98, 1, {0x3e}},
    {0x9c, 1, {0x4b}},
    {0xf0, 6, {0x06, 0x08, 0x08, 0x06, 0x05, 0x1d}},
    {0xf2, 6, {0x00, 0x01, 0x09, 0x07, 0x04, 0x23}},
    {0xf1, 6, {0x3b, 0x68, 0x66, 0x36, 0x35, 0x2f}},
    {0xf3, 6, {0x37, 0x6a, 0x66, 0x37, 0x35, 0x35}},
    {0xfa, 2, {0x80, 0x0f}},
    {0xbe, 1, {0x11}},
    {0xcb, 1, {0x02}},
    {0xcd, 1, {0x22}},
    {0x9b, 1, {0xff}},
    {0x35, 1, {0x00}},
    {0x44, 2, {0x00, 0x1a}},
};

static int write_register(uint8_t command, const uint8_t *data, unsigned count)
{
    display_port_data(0);
    display_port_select(1);
    int status = display_port_write(command);
    if (status == 0 && count) {
        display_port_data(1);
        for (unsigned i = 0; i < count && status == 0; ++i) {
            status = display_port_write(data[i]);
        }
    }
    display_port_select(0);
    return status;
}

int gc9307_init(void)
{
    cached_rows_valid = 0;
    if (display_port_reset(1)) {
        display_port_delay_ms(10);
        display_port_reset(0);
        display_port_delay_ms(10);
        display_port_reset(1);
    } else {
        display_port_delay_ms(120);
        if (write_register(0x01, NULL, 0) != 0) {
            return -1;
        }
    }
    display_port_delay_ms(120);

    display_port_data(0);
    display_port_select(1);
    int status = display_port_write(0xfe);
    if (status == 0) {
        status = display_port_write(0xef);
    }
    display_port_select(0);
    if (status != 0) {
        return status;
    }
    for (unsigned i = 0; i < sizeof(init_registers) / sizeof(init_registers[0]); ++i) {
        const struct gc9307_register *reg = &init_registers[i];
        if (write_register(reg->command, reg->data, reg->count) != 0) {
            return -1;
        }
    }
    if (write_register(0x11, NULL, 0) != 0) {
        return -1;
    }
    display_port_delay_ms(120);
    status = write_register(0x29, NULL, 0);
    display_port_delay_ms(20);
    return status;
}

int gc9307_begin_frame(void)
{
    return gc9307_begin_rect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
}

int gc9307_begin_rect(unsigned x, unsigned y, unsigned width, unsigned height)
{
    if (!width || !height || x >= DISPLAY_WIDTH || y >= DISPLAY_HEIGHT ||
        width > DISPLAY_WIDTH - x || height > DISPLAY_HEIGHT - y ||
        display_port_dma_wait() != 0) return -1;
    display_port_select(0);
    unsigned last_x = x + width - 1;
    unsigned first_y = y + 34;
    unsigned last_y = first_y + height - 1;
    const uint8_t columns[] = {x >> 8, x & 255, last_x >> 8, last_x & 255};
    const uint8_t rows[] = {first_y >> 8, first_y & 255, last_y >> 8, last_y & 255};
    if (write_register(0x2a, columns, sizeof(columns)) != 0) {
        cached_rows_valid = 0;
        return -1;
    }
    if (!cached_rows_valid || cached_first_y != first_y || cached_last_y != last_y) {
        if (write_register(0x2b, rows, sizeof(rows)) != 0) {
            cached_rows_valid = 0;
            return -1;
        }
        cached_first_y = first_y;
        cached_last_y = last_y;
        cached_rows_valid = 1;
    }
    display_port_data(0);
    display_port_select(1);
    if (display_port_write(0x2c) != 0) {
        display_port_select(0);
        return -1;
    }
    display_port_data(1);
    return 0;
}

int gc9307_end_frame(void)
{
    int status = display_port_dma_wait();
    display_port_select(0);
    return status;
}
#endif
