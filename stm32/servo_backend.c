/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "servo_backend.h"
#include "board.h"
#include "hexapod_hal.h"
#include "platform.h"
static zp_serial_t bus;
static bool available;
static bool fault_reported;
bool servo_backend_init(void) {
    const zp_transport_t io = {platform_servo_start, platform_servo_state, platform_servo_abort,
                               platform_now_ms};
    available = zp_init(&bus, board_joints, &io, ZP_OUTPUT_PERIOD_MS);
    hal_debug_printf("[SERVO] ZP35D UART2 115200 8N1, period=%u ms, motion=%u\r\n",
                     ZP_OUTPUT_PERIOD_MS, platform_motion_allowed());
    return available;
}
bool servo_backend_stage(uint8_t id, int16_t angle) {
    if (!platform_motion_allowed())
        return false;
    return zp_stage(&bus, id, angle);
}
bool servo_backend_stage_p(uint8_t id, uint16_t p) {
    if (!platform_motion_allowed())
        return false;
    if (p < 500 || p > 2500)
        return zp_stage_p(&bus, id, p);
    int16_t angle = (int16_t)(((int32_t)p - 1500) * 2700 / 2000);
    return zp_stage(&bus, id, angle);
}
void servo_backend_poll(void) {
    if (!available)
        return;
    zp_poll(&bus);
    if (bus.fault && !fault_reported) {
        hal_debug_printf("[SERVO] FAULT latched, target output inhibited\r\n");
        fault_reported = true;
        hal_servo_power_set_all(false);
    }
}
void servo_backend_stop(void) {
    if (available && platform_motion_allowed())
        zp_stop(&bus);
}
uint8_t servo_backend_last_count(void) {
    uint32_t bits = bus.active ? bus.inflight_mask : 0;
    uint8_t count = 0;
    while (bits) {
        count += bits & 1U;
        bits >>= 1;
    }
    return count;
}

bool servo_backend_idle(void) {
    return available && !bus.fault && !bus.active && !bus.dirty && !bus.stopping;
}
