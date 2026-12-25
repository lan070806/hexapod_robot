#include "keyboard.h"
#include <string.h>

#define BIT(n) (1u << (n))
static void clear_motion(control_state_t *control)
{
    control->travel_length = (coord3d_t){0};
    control->body_rot = (coord3d_t){0};
}
void keyboard_cancel(keyboard_t *keyboard, control_state_t *control)
{
    keyboard->active = false;
    keyboard->mask = 0;
    clear_motion(control);
    control->robot_on = false;
}
void keyboard_poll(keyboard_t *keyboard, control_state_t *control, uint32_t now)
{
    if (keyboard->active && now - keyboard->last_ms >= KEYBOARD_TIMEOUT_MS)
        keyboard_cancel(keyboard, control);
}
static bool parse_uint32(const char **cursor, uint32_t *value)
{
    *value = 0;
    if (**cursor < '0' || **cursor > '9') return false;
    do {
        unsigned digit = (unsigned)(**cursor - '0');
        if (*value > (UINT32_MAX - digit) / 10u) return false;
        *value = *value * 10u + digit;
        ++*cursor;
    } while (**cursor >= '0' && **cursor <= '9');
    return true;
}
static int axis(uint32_t mask, unsigned positive, unsigned negative)
{
    return !!(mask & BIT(positive)) - !!(mask & BIT(negative));
}
static int32_t clamp(int32_t value, int32_t low, int32_t high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}
bool keyboard_frame(keyboard_t *keyboard, control_state_t *control, const char *line,
                    uint32_t now, const keyboard_limits_t *limits)
{
    uint32_t session, sequence, mask;
    if (strncmp(line, "!KEY ", 5)) return false;
    const char *cursor = line + 5;
    if (!parse_uint32(&cursor, &session) || *cursor++ != ' ' ||
        !parse_uint32(&cursor, &sequence) || *cursor++ != ' ' ||
        !parse_uint32(&cursor, &mask) || *cursor || mask >= BIT(22) || !session) return false;
    keyboard_poll(keyboard, control, now);
    if (keyboard->seen && session == keyboard->session &&
        (!keyboard->active || sequence <= keyboard->sequence)) return false;
    if (!keyboard->seen || session != keyboard->session || !keyboard->active) {
        if (keyboard->active || mask) return false;
        keyboard_cancel(keyboard, control);
        keyboard->session = session;
        keyboard->seen = true;
        keyboard->active = true;
        keyboard->height_ms = now;
    }
    uint32_t pressed = mask & ~keyboard->mask;
    keyboard->sequence = sequence;
    keyboard->mask = mask;
    keyboard->last_ms = now;
    if (mask & BIT(21)) { keyboard_cancel(keyboard, control); return true; }
    if (mask & BIT(20)) { clear_motion(control); return true; }
    if ((pressed & BIT(8)) && !(mask & 255u)) control->robot_on = !control->robot_on;
    if (pressed & BIT(9)) control->balance_mode = !control->balance_mode;
    for (unsigned i = 0; i < 5; ++i)
        if (pressed & BIT(10 + i)) control->gait_type = (uint8_t)i;
    for (unsigned i = 0; i < 3; ++i)
        if (pressed & BIT(15 + i)) control->stance_mode = (int8_t)i - 1;
    control->leg_lift_height = (int16_t)clamp(control->leg_lift_height +
        5 * axis(pressed, 19, 18), limits->lift_min, limits->lift_max);
    clear_motion(control);
    if (!control->robot_on) { keyboard->height_ms = now; return true; }
    int forward = axis(mask, 0, 1), strafe = axis(mask, 2, 3);
    int turn = axis(mask, 4, 5);
    if (control->balance_mode) {
        control->body_rot.x = strafe * limits->rotation / 4;
        control->body_rot.y = turn * limits->rotation / 4;
        control->body_rot.z = -forward * limits->rotation / 4;
    } else {
        control->travel_length.x = forward * limits->forward;
        control->travel_length.z = strafe * limits->strafe;
        control->travel_length.y = turn * limits->turn;
    }
    /* Integrate from elapsed time, independently of key event frequency. */
    uint32_t elapsed = now - keyboard->height_ms;
    if (elapsed >= 100u) {
        control->body_pos.y = clamp(control->body_pos.y +
            axis(mask, 6, 7) * (int32_t)(elapsed / 100u), -limits->height, limits->height);
        keyboard->height_ms = now;
    }
    return true;
}
