#ifndef SERVO_BACKEND_H
#define SERVO_BACKEND_H
#include <stdbool.h>
#include <stdint.h>
bool servo_backend_init(void);
bool servo_backend_stage(uint8_t, int16_t);
bool servo_backend_stage_p(uint8_t, uint16_t);
void servo_backend_poll(void);
void servo_backend_stop(void);
uint8_t servo_backend_last_count(void);
bool servo_backend_idle(void);
#endif
