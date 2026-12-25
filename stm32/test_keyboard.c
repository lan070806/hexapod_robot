#include "keyboard.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define BIT(n) (1u << (n))
static keyboard_limits_t limits = {60, 40, 40, 400, 90, 5, 60};
static uint32_t seq;
static uint32_t session = 123;
static bool frame(keyboard_t *k, control_state_t *c, uint32_t now, uint32_t mask)
{
    char line[48];
    snprintf(line, sizeof line, "!KEY %u %u %u", session, ++seq, mask);
    return keyboard_frame(k, c, line, now, &limits);
}
int main(void)
{
    keyboard_t k = {0};
    control_state_t c = {.leg_lift_height = 30};
    assert(!frame(&k, &c, 0, BIT(8))); /* Neutral handshake required. */
    assert(frame(&k, &c, 0, 0));
    assert(frame(&k, &c, 10, BIT(8)) && c.robot_on);
    assert(frame(&k, &c, 20, BIT(8)) && c.robot_on); /* No held-key toggle. */
    assert(frame(&k, &c, 30, BIT(0)|BIT(2)|BIT(4)));
    assert(c.travel_length.x == 60 && c.travel_length.z == 40 && c.travel_length.y == 40);
    assert(frame(&k, &c, 40, BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)));
    assert(!c.travel_length.x && !c.travel_length.y && !c.travel_length.z);
    assert(frame(&k, &c, 50, 0) && !c.travel_length.x);
    assert(frame(&k, &c, 60, BIT(9)) && c.balance_mode);
    assert(frame(&k, &c, 70, BIT(0)|BIT(2)|BIT(4)));
    assert(c.body_rot.x == 100 && c.body_rot.y == 100 && c.body_rot.z == -100);
    assert(!c.travel_length.x);
    assert(frame(&k, &c, 100, BIT(6)) && c.body_pos.y == 1);
    assert(frame(&k, &c, 150, BIT(6)) && c.body_pos.y == 1);
    assert(frame(&k, &c, 200, BIT(6)) && c.body_pos.y == 2);
    c.body_pos.y = 90;
    assert(frame(&k, &c, 300, BIT(6)) && c.body_pos.y == 90);
    assert(frame(&k, &c, 310, BIT(14)|BIT(15)|BIT(19)));
    assert(c.gait_type == 4 && c.stance_mode == -1 && c.leg_lift_height == 35);
    assert(frame(&k, &c, 320, BIT(19)) && c.leg_lift_height == 35);
    c.leg_lift_height = 59;
    assert(frame(&k, &c, 330, 0));
    assert(frame(&k, &c, 340, BIT(19)) && c.leg_lift_height == 60);
    c.leg_lift_height = 6;
    assert(frame(&k, &c, 350, BIT(18)) && c.leg_lift_height == 5);
    assert(frame(&k, &c, 360, BIT(20)|BIT(0)));
    assert(!c.travel_length.x && !c.body_rot.z && c.robot_on);
    uint32_t valid_time = k.last_ms;
    const char *bad[] = {"!KEY", "!KEY ", "!KEY 1", "!KEY 1 2", "!KEY 1 2 3 junk",
        "!KEY 1 2 -1", "!KEY 1 2 4194304", "!KEY 4294967296 2 0", "!KEY 0 2 0",
        "!KEY 1 4294967296 0", "!KEY 1 2 4294967296", "!KEY 1 2 0 "};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        assert(!keyboard_frame(&k, &c, bad[i], 370, &limits));
        assert(k.last_ms == valid_time);
    }
    char replay[48];
    snprintf(replay, sizeof replay, "!KEY 123 %u 1", seq);
    assert(!keyboard_frame(&k, &c, replay, 370, &limits));
    assert(!keyboard_frame(&k, &c, "!KEY 124 1 0", 370, &limits));
    keyboard_poll(&k, &c, 759);
    assert(c.robot_on);
    keyboard_poll(&k, &c, 760);
    assert(!c.robot_on && !k.active && !c.body_rot.x);
    assert(!frame(&k, &c, 770, BIT(0)|BIT(8))); /* No rearm on stale held keys. */
    assert(!frame(&k, &c, 775, 0)); /* Expired session stays retired. */
    session = 125; seq = 0;
    assert(frame(&k, &c, 780, 0));
    assert(frame(&k, &c, 790, BIT(8)) && c.robot_on);
    assert(frame(&k, &c, 800, BIT(21)) && !c.robot_on && !k.active);
    session = 126; seq = 0;
    assert(frame(&k, &c, UINT32_MAX - 100, 0));
    assert(frame(&k, &c, UINT32_MAX - 90, BIT(8)) && c.robot_on);
    keyboard_poll(&k, &c, 308); /* unsigned millisecond wrap */
    assert(c.robot_on);
    keyboard_poll(&k, &c, 309);
    assert(!c.robot_on);
    assert(keyboard_frame(&k, &c, "!KEY 124 1 0", 320, &limits));
    assert(frame(&k, &c, 330, BIT(8)) == false); /* Old session cannot take over. */
    puts("keyboard firmware tests passed");
}
