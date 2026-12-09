#include "../display/display_config.h"

/* Compile the UI API only when the legacy UI is selected. */
#if AD1X_DISPLAY_LEGACY_UI
#include "ui_api.c"
#endif
