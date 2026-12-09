#include "config.h"
#include "common.h"
#include "app_config.h"
#include "device.h"
#include "norflash.h"
#include "spi1.h"
#include "../../../src/display/display_config.h"
/* #include "sdmmc/sd_host_api.h" */
#include "app_config.h"

#define LOG_TAG_CONST       MAIN
#define LOG_TAG             "[dev list]"
#include "log.h"

// *INDENT-OFF*
// ch58 spi1/2:crossbar
#if EXT_FLASH_EN && !AD1X_DISPLAY_ONLY
const struct spi_platform_data spi1_p_data = {
    .port = {
         IO_PORTA_09,//clk crossbar
         IO_PORTA_10,//do  crossbar
         IO_PORTA_11,//di  crossbar
         IO_PORTC_01,//d2  crossbar
         IO_PORTC_02,//d3  crossbar
    },
    .mode = HW_SPI_WORK_MODE,
    .clk = 10000000,
    .role = SPI_ROLE_MASTER,
};
#endif
#if EXT_FLASH_EN || AD1X_DISPLAY_ONLY
const struct spi_platform_data spi2_p_data = {
    .port = {
         IO_PORTA_07,//clk crossbar
         IO_PORTA_08,//do  crossbar
         IO_PORTA_09,//di  crossbar
         0xff,//d2  no
         0xff,//d3  no
    },
    .mode = SPI_MODE_UNIDIR_2BIT,
    .clk = 10000000,
    .role = SPI_ROLE_MASTER,
};

#endif
#if EXT_FLASH_EN && !AD1X_DISPLAY_ONLY
//norflash
NORFLASH_DEV_PLATFORM_DATA_BEGIN(norflash_data)
.spi_hw_num = SPI_HW_NUM,
.spi_cs_port = IO_PORTA_12,//SPI_CS_PORT_SEL,
.spi_read_width = SPI_READ_DATA_WIDTH,
.spi_pdata = &spi1_p_data,
.start_addr = 0,
.size = 2 * 1024 * 1024,
NORFLASH_DEV_PLATFORM_DATA_END()
#endif


/************************** otg data****************************/
extern const struct device_operations mass_storage_ops;
REGISTER_DEVICES(device_table) = {
#if EXT_FLASH_EN && !AD1X_DISPLAY_ONLY
#if TCFG_USB_EXFLASH_UDISK_ENABLE
    {.name = __EXT_FLASH_NANE, .ops = &norflash_dev_ops, .priv_data = (void *) &norflash_data},
#else
    {.name = __EXT_FLASH_NANE, .ops = &norfs_dev_ops, .priv_data = (void *) &norflash_data},
#endif
#endif
    {.name = __SFC_NANE, .ops = &sfc_dev_ops, .priv_data = (void *)NULL},
};

