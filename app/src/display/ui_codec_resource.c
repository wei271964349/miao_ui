#include "display_config.h"
#if AD1X_DISPLAY_ONLY && AD1X_DISPLAY_USE_JPEG && AD1X_DISPLAY_JPEG_PROFILE_MCU_LOAD
#include "display_port.h"
void xw_ui_jpeg_profile(int high)
{
    display_port_profile(DISPLAY_PROFILE_DECODE, high);
}
#endif

#if AD1X_DISPLAY_ONLY && (AD1X_DISPLAY_USE_HUFF565 || AD1X_DISPLAY_USE_PREDICT565)
#include <stdint.h>
#include <stddef.h>
#if AD1X_DISPLAY_USE_PREDICT565
#include "resources/predict565/huff565_codebook.h"
#else
#include "resources/huff565/huff565_codebook.h"
#endif

/* 只暴露素材码表，算法在 xw_ui_lib.a 中；每次导入资源后重新链接固件即可。 */
const char *xw_ui_huff565_codebook(const uint16_t **palette, const uint8_t **lengths)
{
    if (palette == NULL) {
        return NULL;
    }
    if (lengths == NULL) {
        return NULL;
    }
    *palette = huff565_rgb_deltas;
    *lengths = huff565_code_lengths;
#if AD1X_DISPLAY_USE_PREDICT565
    return "P565";
#else
    return "H565";
#endif
}
#endif
