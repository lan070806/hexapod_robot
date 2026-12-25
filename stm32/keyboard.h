#ifndef F407_KEYBOARD_H
#define F407_KEYBOARD_H
#include "hexapod_types.h"
#define KEYBOARD_TIMEOUT_MS 400u
/* Snapshot bits 0..7 = W/S/A/D/Q/E/R/F, 8 = Enter, 9 = B,
 * 10..14 = 1..5, 15..17 = narrow/normal/wide, 18/19 = Z/X,
 * 20 = Space, 21 = Escape. State changes use rising edges. */
typedef struct {
    uint32_t session, sequence, last_ms, mask, height_ms;
    bool active, seen;
} keyboard_t;
typedef struct {
    int32_t forward, strafe, turn, rotation, height, lift_min, lift_max;
} keyboard_limits_t;
bool keyboard_frame(keyboard_t *keyboard, control_state_t *control, const char *line,
                    uint32_t now, const keyboard_limits_t *limits);
void keyboard_poll(keyboard_t *keyboard, control_state_t *control, uint32_t now);
void keyboard_cancel(keyboard_t *keyboard, control_state_t *control);
#endif
