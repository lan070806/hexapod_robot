/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef F407_PLATFORM_H
#define F407_PLATFORM_H
#include "stm32f407xx.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
typedef unsigned int uint;
typedef uint64_t absolute_time_t;
typedef USART_TypeDef uart_inst_t;
typedef I2C_TypeDef i2c_inst_t;
#define uart0 USART3
#define uart1 UART4
#define i2c1 I2C1
#define GPIO_IN 0
#define GPIO_OUT 1
#define GPIO_FUNC_SIO 0
#define GPIO_FUNC_UART 1
#define GPIO_FUNC_I2C 2
#define GPIO_FUNC_PWM 3
#define GPIO_FUNC_NULL 4
#define UART_PARITY_NONE 0
#define UART1_IRQ UART4_IRQn
#define PWM_CHAN_A 0
#define PWM_CHAN_B 1
#define PICO_ERROR_TIMEOUT (-1)
#define XIP_BASE 0x08000000UL
#define __no_inline_not_in_flash_func(name) name
#define IO_BANK0_GPIO0_STATUS_INFROMPAD_BITS 1

void stdio_init_all(void);
absolute_time_t get_absolute_time(void);
uint32_t to_ms_since_boot(absolute_time_t);
absolute_time_t make_timeout_time_us(uint64_t);
void sleep_ms(uint32_t);
void sleep_us(uint64_t);
void busy_wait_us(uint64_t);
void tight_loop_contents(void);
int getchar_timeout_us(uint32_t);
void gpio_init(uint);
void gpio_set_dir(uint, bool);
void gpio_set_function(uint, uint);
void gpio_pull_up(uint);
void gpio_disable_pulls(uint);
void gpio_put(uint, bool);
bool gpio_get(uint);
uint uart_init(uart_inst_t *, uint);
void uart_deinit(uart_inst_t *);
bool uart_is_enabled(uart_inst_t *);
bool uart_is_readable(uart_inst_t *);
char uart_getc(uart_inst_t *);
void uart_putc(uart_inst_t *, char);
void uart_set_format(uart_inst_t *, uint, uint, uint);
void uart_set_irq_enables(uart_inst_t *, bool, bool);
void irq_set_exclusive_handler(uint, void (*)(void));
void irq_set_enabled(uint, bool);
uint32_t save_and_disable_interrupts(void);
void restore_interrupts(uint32_t);
uint i2c_init(i2c_inst_t *, uint);
void i2c_deinit(i2c_inst_t *);
int i2c_write_blocking_until(i2c_inst_t *, uint8_t, const uint8_t *, size_t, bool, absolute_time_t);
int i2c_read_blocking_until(i2c_inst_t *, uint8_t, uint8_t *, size_t, bool, absolute_time_t);
void adc_init(void);
void adc_gpio_init(uint);
void adc_select_input(uint);
uint16_t adc_read(void);
uint pwm_gpio_to_slice_num(uint);
uint pwm_gpio_to_channel(uint);
void pwm_set_wrap(uint, uint16_t);
void pwm_set_chan_level(uint, uint, uint16_t);
void pwm_set_enabled(uint, bool);
void pwm_set_clkdiv(uint, float);
void watchdog_enable(uint32_t, bool);
void watchdog_update(void);
void flash_range_erase(uint32_t, size_t);
void flash_range_program(uint32_t, const uint8_t *, size_t);
typedef struct {
    volatile uint32_t load, reason;
} watchdog_shadow_t;
extern watchdog_shadow_t *watchdog_hw;
bool platform_servo_start(const uint8_t *, size_t);
int platform_servo_state(void);
void platform_servo_abort(void);
uint32_t platform_now_ms(void);
bool platform_motion_allowed(void);
void platform_poll(void);
bool usb_console_init(void);
void usb_console_poll(void);
int usb_console_read(void);
void usb_console_write(const char *,size_t);
#endif
