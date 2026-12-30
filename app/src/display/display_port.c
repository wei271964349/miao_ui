#include "display_config.h"
#if AD1X_DISPLAY_ONLY

#include "config.h"
#include "common.h"
#include "display_board.h"
#include "display_port.h"
#include "clock.h"
#include "jiffies.h"
#if DISPLAY_PROFILE_ENABLE || defined(CPU_SH55)
#include "sfr.h"
#endif

#define LOG_TAG_CONST NORM
#define LOG_TAG "[display]"
#include "log.h"

const struct spi_platform_data spi1_p_data = {
    .port = {DISPLAY_SPI_PORTS},
    .mode = SPI_MODE_UNIDIR_1BIT,
    .clk = DISPLAY_SPI_HZ,
    .role = SPI_ROLE_MASTER,
};

static int dma_pending;

static void pin_output(int pin, int high)
{
    if (pin != DISPLAY_PIN_UNUSED) {
        gpio_write(pin, high);
        gpio_set_direction(pin, 0);
    }
}

int display_port_open(void)
{
    pin_output(DISPLAY_CS_PIN, 1);
    pin_output(DISPLAY_DC_PIN, 1);
    pin_output(DISPLAY_RESET_PIN, 1);
    pin_output(DISPLAY_BACKLIGHT_PIN, 0);
    pin_output(DISPLAY_POWER_PIN, 0);
#if DISPLAY_PROFILE_ENABLE
    /* 仅在测量时占用 PA0、PA1 和 PA5，初始电平为低。 */
    pin_output(IO_PORTA_00, 0);
    pin_output(IO_PORTA_01, 0);
    pin_output(IO_PORTA_05, 0);
#endif
    if (spi_open(SPI1) != 0) {
        return -1;
    }
    spi_set_ie(SPI1, 0);
    spi_clear_pending(SPI1);

    const unsigned source = clk_get("lsb");
    if (!source) {
        return -1;
    }
    /* The SDK rounds its divisor down. Select a baud value that uses the
     * next divisor up when the requested clock does not divide the LSB. */
    const unsigned divider = (source + DISPLAY_SPI_HZ - 1) / DISPLAY_SPI_HZ;
    return spi_set_baud(SPI1, source / divider);
}

void display_port_select(int active)
{
#if defined(CPU_SH55)
    _Static_assert(DISPLAY_CS_PIN == IO_PORTA_11, "Update the AD15 fast CS pin");
    if (active) JL_PORTA->OUT &= ~(1u << 11);
    else JL_PORTA->OUT |= 1u << 11;
#else
    gpio_write(DISPLAY_CS_PIN, !active);
#endif
}

void display_port_data(int is_data)
{
#if defined(CPU_SH55)
    _Static_assert(DISPLAY_DC_PIN == IO_PORTA_13, "Update the AD15 fast DC pin");
    if (is_data) JL_PORTA->OUT |= 1u << 13;
    else JL_PORTA->OUT &= ~(1u << 13);
#else
    gpio_write(DISPLAY_DC_PIN, is_data);
#endif
}

int display_port_reset(int high)
{
    if (DISPLAY_RESET_PIN == DISPLAY_PIN_UNUSED) {
        return 0;
    }
    gpio_write(DISPLAY_RESET_PIN, high);
    return 1;
}

void display_port_backlight(int enabled)
{
    if (DISPLAY_BACKLIGHT_PIN != DISPLAY_PIN_UNUSED) {
        gpio_write(DISPLAY_BACKLIGHT_PIN, enabled);
    }
}

void display_port_power(int enabled)
{
    if (DISPLAY_POWER_PIN != DISPLAY_PIN_UNUSED) {
        if (enabled) {
            pin_output(DISPLAY_POWER_PIN, 0);
        } else {
            gpio_set_direction(DISPLAY_POWER_PIN, 1);
            gpio_set_pull_up(DISPLAY_POWER_PIN, 0);
            gpio_set_pull_down(DISPLAY_POWER_PIN, 0);
        }
    }
}

#if defined(CPU_SH55)
DISPLAY_HOT_CODE
#endif
int display_port_write(uint8_t byte)
{
#if defined(CPU_SH55)
    /* SPI1 is owned by this display-only application. Match spi_send_byte's
     * register sequence without querying/dividing clocks for every LCD byte.
     * The caller waits for pixel DMA before changing the command/data mode. */
    JL_SPI1->CON &= ~(1u << 12);
    JL_SPI1->BUF = byte;
    unsigned retry = 100000;
    while (!(JL_SPI1->CON & (1u << 15))) {
        if (--retry == 0) return -1;
    }
    JL_SPI1->CON |= 1u << 14;
    return 0;
#else
    return spi_send_byte(SPI1, byte);
#endif
}

int display_port_dma_wait(void)
{
    if (dma_pending) {
#if AD1X_J444_DMA_READY && defined(CPU_SH55) && AD1X_DISPLAY_USE_JPEG && AD1X_DISPLAY_JPEG_444 && AD1X_DISPLAY_JPEG_QUALITY == 55
        /* SPI1 is display-owned. Match the SH55 SDK pending/clear bits. */
        if (!(JL_SPI1->CON & (1u << 15))) {
            uint32_t start = display_port_ticks();
            while (!(JL_SPI1->CON & (1u << 15))) {
                if (display_port_ticks() - start >= 10) {
                    return -1;
                }
                display_port_watchdog();
            }
        }
        JL_SPI1->CON |= 1u << 14;
#else
        uint32_t start = display_port_ticks();
        while (!spi_get_pending(SPI1)) {
            if (display_port_ticks() - start >= 10) {
                return -1;
            }
            display_port_watchdog();
        }
        spi_clear_pending(SPI1);
#endif
        dma_pending = 0;
    }
    return 0;
}

int display_port_dma_submit(uint8_t *data, unsigned bytes)
{
    if (display_port_dma_wait() != 0) {
        return -1;
    }
    asm volatile("csync" ::: "memory");
    spi_dma_set_addr_for_isr(SPI1, data, bytes, 0);
    dma_pending = 1;
    asm volatile("csync" ::: "memory");
    return 0;
}

void display_port_delay_ms(unsigned ms)
{
    uint32_t start = display_port_ticks();
    unsigned ticks = (ms + 9) / 10 + 1;
    while (display_port_ticks() - start < ticks) {
        display_port_watchdog();
    }
}

uint32_t display_port_ticks(void)
{
    return jiffies;
}

#if AD1X_DISPLAY_TIMING
extern volatile u32 display_ticks_2ms;

uint32_t display_port_ticks_2ms(void)
{
    return display_ticks_2ms;
}

void display_port_report_timing(unsigned frame_ms, unsigned max_fps)
{
    log_info(" frame_est=%u ms, max_fps_est=%u", frame_ms, max_fps);
}
#endif

void display_port_watchdog(void)
{
    wdt_clear();
}

void display_port_profile(enum display_profile signal, int high)
{
#if DISPLAY_PROFILE_ENABLE
    /* PA0/PA1/PA5: 010 color, 111 composition, 011 DMA, 010 return.
     * Change all marker bits in one port write, preserving LCD control pins. */
    if (signal == DISPLAY_PROFILE_COMPOSE) {
        unsigned bits = (1u << 1) | (1u << 5);
        if (high) bits |= 1u;
        JL_PORTA->OUT = (JL_PORTA->OUT & ~0x23u) | bits;
        return;
    }
    const unsigned masks[] = {1u << 0, 1u << 1, 1u << 5};
    if (high) {
        JL_PORTA->OUT |= masks[signal];
    } else {
        JL_PORTA->OUT &= ~masks[signal];
    }
#else
    (void)signal;
    (void)high;
#endif
}

void display_port_error(const char *message)
{
    log_error("%s", message);
}
#endif
