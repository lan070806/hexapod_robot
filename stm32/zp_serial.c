/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "zp_serial.h"
#include <string.h>

static void decimal(char *out, unsigned value, unsigned digits) {
    while (digits) {
        out[--digits] = (char)('0' + value % 10U);
        value /= 10U;
    }
}

size_t zp_encode_move(char *out, size_t capacity, uint8_t id, uint16_t position, uint16_t time_ms) {
    if (!out || capacity < 15 || id >= 255 || position < 500 || position > 2500 || time_ms == 0 ||
        time_ms > 9999)
        return 0;
    out[0] = '#';
    decimal(out + 1, id, 3);
    out[4] = 'P';
    decimal(out + 5, position, 4);
    out[9] = 'T';
    decimal(out + 10, time_ms, 4);
    out[14] = '!';
    return 15;
}

bool zp_init(zp_serial_t *bus, const zp_joint_t *joints, const zp_transport_t *io,
             uint16_t period_ms) {
    if (!bus || !joints || !io || !io->start_tx || !io->tx_state || !io->abort_tx || !io->now_ms ||
        period_ms < 40 || period_ms > 9999)
        return false;
    memset(bus, 0, sizeof(*bus));
    bus->io = *io;
    bus->period_ms = period_ms;
    memcpy(bus->joints, joints, sizeof(bus->joints));
    for (unsigned i = 0; i < ZP_JOINTS; ++i) {
        const zp_joint_t *j = joints + i;
        if (j->id >= 255 || (j->direction != 1 && j->direction != -1) || j->min_p < 500 ||
            j->max_p > 2500 || j->min_p > j->center_p || j->center_p > j->max_p ||
            !j->max_p_per_second)
            return false;
        for (unsigned k = 0; k < i; ++k)
            if (joints[k].id == j->id)
                return false;
    }
    uint32_t now = bus->io.now_ms();
    for (unsigned i = 0; i < ZP_JOINTS; ++i) {
        bus->sent[i] = joints[i].center_p;
        bus->sent_at[i] = now;
        if (joints[i].verified)
            bus->sent_mask |= 1UL << i;
    }
    bus->configured = true;
    return true;
}

bool zp_angle_to_p(const zp_joint_t *joint, int16_t angle, uint16_t *position) {
    if (!joint || !position)
        return false;
    /* ZP35D 270-degree positioning mode, 2000 P per 2700 tenths.
     * Reject out-of-range targets instead of clamping them. */
    int32_t numerator = (int32_t)angle * 2000 * joint->direction;
    int32_t delta = (numerator >= 0) ? (numerator + 1350) / 2700 : -((-numerator + 1350) / 2700);
    int32_t result = (int32_t)joint->center_p + delta;
    if (result < joint->min_p || result > joint->max_p)
        return false;
    *position = (uint16_t)result;
    return true;
}

bool zp_stage_p(zp_serial_t *bus, uint8_t id, uint16_t position) {
    if (!bus || !bus->configured || bus->fault || bus->stopping || id >= ZP_JOINTS)
        return false;
    const zp_joint_t *joint = bus->joints + id;
    if (!joint->verified || position < joint->min_p || position > joint->max_p) {
        bus->fault = true;
        bus->dirty = 0;
        zp_stop(bus);
        return false;
    }
    bus->target[id] = position;
    bus->dirty |= 1UL << id;
    return true;
}

bool zp_stage(zp_serial_t *bus, uint8_t id, int16_t angle) {
    uint16_t position;
    if (!bus || id >= ZP_JOINTS)
        return false;
    if (!zp_angle_to_p(bus->joints + id, angle, &position)) {
        bus->fault = true;
        bus->dirty = 0;
        zp_stop(bus);
        return false;
    }
    return zp_stage_p(bus, id, position);
}

static bool start_stop(zp_serial_t *bus) {
    bus->tx_size = 0;
    for (unsigned i = 0; i < ZP_JOINTS; ++i) {
        if (!bus->joints[i].verified)
            continue;
        char *frame = (char *)bus->tx + bus->tx_size;
        frame[0] = '#';
        decimal(frame + 1, bus->joints[i].id, 3);
        memcpy(frame + 4, "PDST!", 5);
        bus->tx_size += 9;
    }
    if (!bus->tx_size) {
        bus->stopping = false;
        return true;
    }
    bus->active = bus->io.start_tx(bus->tx, bus->tx_size);
    bus->started_at = bus->io.now_ms();
    if (!bus->active)
        bus->stopping = false;
    return bus->active;
}

void zp_stop(zp_serial_t *bus) {
    if (!bus || !bus->configured)
        return;
    bus->dirty = 0;
    /* Preserve the last issued targets as speed-limit anchors. */
    if (bus->active)
        bus->io.abort_tx();
    bus->active = false;
    bus->stopping = true;
    bus->inflight_mask = 0;
    if (!start_stop(bus))
        bus->fault = true;
}

void zp_poll(zp_serial_t *bus) {
    if (!bus || !bus->configured)
        return;
    uint32_t now = bus->io.now_ms();
    if (bus->active) {
        int state = bus->io.tx_state();
        /* Timeout is based on transmitted bytes at 115200 8N1 + margin. */
        uint32_t timeout = (uint32_t)((bus->tx_size * 10000U + 115199U) / 115200U) + 10U;
        if (state < 0 || (state > 0 && now - bus->started_at > timeout)) {
            bool was_stopping = bus->stopping;
            bus->io.abort_tx();
            bus->active = false;
            bus->fault = true;
            bus->dirty = 0;
            if (was_stopping)
                bus->stopping = false;
            else
                zp_stop(bus);
            return;
        }
        if (state > 0)
            return;
        bus->active = false;
        if (bus->stopping) {
            bus->stopping = false;
            return;
        }
        for (unsigned i = 0; i < ZP_JOINTS; ++i) {
            if (!(bus->inflight_mask & (1UL << i)))
                continue;
            bus->sent[i] = bus->inflight[i];
            bus->sent_at[i] = bus->started_at;
        }
        bus->sent_mask |= bus->inflight_mask;
    }
    if (bus->fault || !bus->dirty || now - bus->last_frame_at < bus->period_ms)
        return;
    uint32_t mask = bus->dirty;
    /* Validate the whole batch before encoding any command. Rate limits apply
     * between issued targets. First target requires a verified start pose. */
    for (unsigned i = 0; i < ZP_JOINTS; ++i) {
        if (!(mask & (1UL << i)) || !(bus->sent_mask & (1UL << i)))
            continue;
        uint32_t delta = bus->target[i] > bus->sent[i] ? bus->target[i] - bus->sent[i]
                                                       : bus->sent[i] - bus->target[i];
        uint32_t elapsed = now - bus->sent_at[i];
        if (elapsed > bus->period_ms)
            elapsed = bus->period_ms;
        if (delta * 1000U > (uint32_t)bus->joints[i].max_p_per_second * elapsed) {
            bus->fault = true;
            zp_stop(bus);
            return;
        }
    }
    bus->tx_size = 0;
    for (unsigned i = 0; i < ZP_JOINTS; ++i) {
        if (!(mask & (1UL << i)))
            continue;
        bus->inflight[i] = bus->target[i];
        bus->tx_size +=
            zp_encode_move((char *)bus->tx + bus->tx_size, sizeof(bus->tx) - bus->tx_size,
                           bus->joints[i].id, bus->target[i], bus->period_ms);
    }
    bus->inflight_mask = mask;
    bus->dirty = 0;
    bus->started_at = now;
    bus->last_frame_at = now;
    bus->active = bus->io.start_tx(bus->tx, bus->tx_size);
    if (!bus->active) {
        bus->fault = true;
        zp_stop(bus);
    }
}
