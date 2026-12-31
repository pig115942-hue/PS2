#include "input.h"
#include <libpad.h>
#include <string.h>

static char s_pad_buf[256] __attribute__((aligned(64)));
static uint32_t s_prev_buttons = 0;

void input_init(void) {
    padInit(0);
    padPortOpen(0, 0, s_pad_buf);
}

void input_poll(PadInput *out) {
    struct padButtonStatus buttons;
    uint32_t curr = 0;
    out->lx = 0;
    out->ly = 0;

    int state = padGetState(0, 0);
    if (state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1) {
        if (padRead(0, 0, &buttons) != 0) {
            curr = 0xFFFFu ^ buttons.btns;
            out->lx = (int8_t)((int)buttons.ljoy_h - 128);
            out->ly = (int8_t)((int)buttons.ljoy_v - 128);
        }
    }

    out->held = curr;
    out->pressed = curr & ~s_prev_buttons;
    s_prev_buttons = curr;
}
