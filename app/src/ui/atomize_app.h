#ifndef V191_UI_ATOMIZE_APP_H
#define V191_UI_ATOMIZE_APP_H

#include "typedef.h"

/* UI-facing portion of the product status. Set trube_flag before posting the UI message. */
typedef struct {
    volatile u8 trube_flag;
} ui_atomizer_state_t;

extern ui_atomizer_state_t atomizer_var;

#endif
