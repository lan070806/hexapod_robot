/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef F407_BOARD_H
#define F407_BOARD_H
/* Board crystal assumption, verify against the installed board. */
#define BOARD_HSE_HZ 8000000UL
/* Review pin allocation, power hardware, mechanical calibration and start pose
 * against the physical robot before selecting the hardware-enabled build. */
#ifndef BOARD_MOTION_ENABLED
#define BOARD_MOTION_ENABLED 0
#endif
/* ZP logical order RR/RM/RF/LR/LM/LF, each coxa/femur/tibia.
 * Historical IDs are reference values. verified stays false until rechecked.
 * center, sign and ranges below are placeholders, never hardware calibration. */
#include "zp_serial.h"
#define JOINT(id) {id,1,1500,500,2500,200,false}
static const zp_joint_t board_joints[18] = {
    JOINT(6),JOINT(5),JOINT(4),JOINT(12),JOINT(11),JOINT(10),
    JOINT(16),JOINT(17),JOINT(18),JOINT(3),JOINT(2),JOINT(1),
    JOINT(9),JOINT(8),JOINT(7),JOINT(15),JOINT(14),JOINT(13)
};
#undef JOINT
#define ZP_OUTPUT_PERIOD_MS 40
#endif
