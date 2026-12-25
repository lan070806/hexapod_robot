#include "zp_serial.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t now;
static int state;
static bool accepted = true;
static unsigned writes, aborts;
static size_t length;
static uint8_t output[270];
static bool start(const uint8_t *data, size_t size) {
    writes++;
    length = size;
    memcpy(output, data, size);
    state = 1;
    return accepted;
}
static int status(void) {
    return state;
}
static void abort_tx(void) {
    aborts++;
    state = 0;
}
static uint32_t time_ms(void) {
    return now;
}
static zp_joint_t joints[18];
static zp_serial_t bus;
static void setup(void) {
    now = 0;
    state = 0;
    accepted = true;
    writes = aborts = 0;
    length = 0;
    for (unsigned i = 0; i < 18; i++)
        joints[i] = (zp_joint_t){i + 1, 1, 1500, 1100, 1900, 200, true};
    const zp_transport_t io = {start, status, abort_tx, time_ms};
    assert(zp_init(&bus, joints, &io, 40));
}
int main(void) {
    char frame[15];
    uint16_t position;
    assert(zp_encode_move(frame, sizeof(frame), 1, 1500, 40) == 15);
    assert(memcmp(frame, "#001P1500T0040!", 15) == 0);
    assert(!zp_encode_move(frame, 14, 1, 1500, 40));
    assert(!zp_encode_move(frame, 15, 255, 1500, 40));
    setup();
    assert(zp_angle_to_p(joints, 135, &position) && position == 1600);
    joints[0].direction = -1;
    assert(zp_angle_to_p(joints, 135, &position) && position == 1400);
    assert(!zp_angle_to_p(joints, 1350, &position));
    setup();
    joints[1].id = joints[0].id;
    zp_transport_t io = {start, status, abort_tx, time_ms};
    assert(!zp_init(&bus, joints, &io, 40));
    setup();
    assert(!zp_init(&bus, joints, &io, 10));
    setup();
    for (unsigned i = 0; i < 18; i++)
        assert(zp_stage(&bus, i, 0));
    now = 39;
    zp_poll(&bus);
    assert(!writes);
    now = 40;
    zp_poll(&bus);
    assert(writes == 1 && length == 270);
    assert(memcmp(output, "#001P1500T0040!", 15) == 0);
    assert(memcmp(output + 255, "#018P1500T0040!", 15) == 0);
    assert(zp_stage_p(&bus, 0, 1501));
    assert(zp_stage_p(&bus, 0, 1502));
    zp_poll(&bus);
    assert(writes == 1);
    state = 0;
    now = 64;
    zp_poll(&bus);
    assert(bus.sent[0] == 1500);
    now = 80;
    zp_poll(&bus);
    assert(writes == 2 && length == 15);
    assert(memcmp(output, "#001P1502T0040!", 15) == 0);
    setup();
    assert(zp_stage_p(&bus, 0, 1510));
    now = 40;
    zp_poll(&bus);
    assert(bus.fault && length == 162 && memcmp(output, "#001PDST!", 9) == 0);
    setup();
    assert(zp_stage_p(&bus, 0, 1500));
    assert(!zp_stage_p(&bus, 1, 2000));
    now = 40;
    zp_poll(&bus);
    assert(bus.fault && memcmp(output, "#001PDST!", 9) == 0);
    setup();
    assert(zp_stage_p(&bus, 0, 1500));
    now = 40;
    zp_poll(&bus);
    now = 100;
    zp_poll(&bus);
    assert(bus.fault && aborts == 1);
    assert(memcmp(output, "#001PDST!", 9) == 0);
    now = 200;
    zp_poll(&bus);
    assert(!bus.stopping && writes == 2);
    setup();
    assert(zp_stage_p(&bus, 0, 1500));
    now = 40;
    zp_poll(&bus);
    zp_stop(&bus);
    assert(aborts == 1 && length == 162);
    state = 0;
    zp_poll(&bus);
    assert(!bus.active && !bus.stopping);
    setup();
    joints[0].verified = false;
    assert(zp_init(&bus, joints, &io, 40));
    assert(!zp_stage(&bus, 0, 0));
    assert(bus.fault);
    setup();
    accepted = false;
    assert(zp_stage(&bus, 0, 0));
    now = 40;
    zp_poll(&bus);
    assert(bus.fault && !bus.active);
    setup();
    assert(zp_stage(&bus, 0, 0));
    now = 40;
    zp_poll(&bus);
    state = -1;
    zp_poll(&bus);
    assert(bus.fault && aborts == 1);
    puts("ZP serial encoder, mapping, batch, latest-target, rate, stop and faults passed");
}
