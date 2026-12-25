/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ZP_SERIAL_H
#define ZP_SERIAL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { ZP_JOINTS = 18, ZP_FRAME_BYTES = 270 };
typedef struct {
    uint8_t id;
    int8_t direction;
    uint16_t center_p;
    uint16_t min_p;
    uint16_t max_p;
    uint16_t max_p_per_second;
    bool verified;
} zp_joint_t;

/* start_tx must copy the data or retain it until tx_state returns 0.
 * tx_state returns 1 while transmitting, 0 on complete, -1 on error.
 * abort_tx must finish/release the current byte before returning. */
typedef struct {
    bool (*start_tx)(const uint8_t *, size_t);
    int (*tx_state)(void);
    void (*abort_tx)(void);
    uint32_t (*now_ms)(void);
} zp_transport_t;

typedef struct {
    zp_transport_t io;
    zp_joint_t joints[ZP_JOINTS];
    uint16_t target[ZP_JOINTS];
    uint16_t sent[ZP_JOINTS];
    uint16_t inflight[ZP_JOINTS];
    uint32_t dirty;
    uint32_t inflight_mask;
    uint32_t sent_mask;
    uint32_t sent_at[ZP_JOINTS];
    uint32_t started_at;
    uint32_t last_frame_at;
    uint16_t period_ms;
    size_t tx_size;
    uint8_t tx[ZP_FRAME_BYTES];
    bool active;
    bool stopping;
    bool fault;
    bool configured;
} zp_serial_t;

bool zp_init(zp_serial_t *, const zp_joint_t *, const zp_transport_t *, uint16_t);
bool zp_angle_to_p(const zp_joint_t *, int16_t angle_tenths, uint16_t *);
bool zp_stage(zp_serial_t *, uint8_t logical_id, int16_t angle_tenths);
bool zp_stage_p(zp_serial_t *, uint8_t logical_id, uint16_t position);
void zp_poll(zp_serial_t *);
void zp_stop(zp_serial_t *);
size_t zp_encode_move(char *, size_t, uint8_t id, uint16_t p, uint16_t time_ms);
#endif
