/* SPDX-License-Identifier: GPL-3.0-or-later
 * F407 hardware services for the retained upstream application. */
#include "platform.h"
#include "board.h"
#include "servo_backend.h"
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
static volatile uint32_t ticks;
static void (*input_irq)(void);
static watchdog_shadow_t watchdog_shadow;
watchdog_shadow_t *watchdog_hw = &watchdog_shadow;
static uint8_t servo_tx[270];

static bool servo_active;
static uint8_t console_rx[512];
static uint8_t console_tx[4096];
static volatile unsigned console_tx_head, console_tx_tail;
volatile uint32_t console_tx_dropped;
static volatile unsigned console_head, console_tail;
static volatile bool console_overflow;
typedef struct {
    GPIO_TypeDef *port;
    uint8_t bit;
} pin_t;
/* Original GP labels are logical port numbers used by the retained UI. */
static const pin_t pins[30] = {{GPIOB, 10}, {GPIOB, 11}, {GPIOC, 6}, {GPIOC, 7},  {GPIOA, 0},
                               {GPIOA, 1},  {GPIOD, 0},  {GPIOD, 1}, {GPIOD, 2},  {GPIOD, 3},
                               {GPIOD, 4},  {GPIOD, 5},  {GPIOD, 6}, {GPIOD, 12}, {GPIOB, 7},
                               {GPIOB, 6},  {GPIOE, 0},  {GPIOE, 1}, {GPIOE, 2},  {GPIOE, 3},
                               {GPIOE, 4},  {GPIOE, 5},  {GPIOD, 7}, {GPIOC, 0},  {GPIOC, 1},
                               {GPIOD, 13}, {GPIOC, 2},  {GPIOC, 3}, {GPIOC, 4},  {GPIOC, 5}};
static void mode(GPIO_TypeDef *port, unsigned pin, unsigned value, unsigned af) {
    port->MODER = (port->MODER & ~(3UL << (pin * 2))) | (value << (pin * 2));
    port->AFR[pin / 8] =
        (port->AFR[pin / 8] & ~(15UL << ((pin % 8) * 4))) | (af << ((pin % 8) * 4));
}
uint32_t platform_now_ms(void) {
    return ticks;
}
void SysTick_Handler(void) {
    ++ticks;
}
void UART4_IRQHandler(void) {
    if (input_irq)
        input_irq();
}
void USART1_IRQHandler(void) {
    uint32_t status = USART1->SR;
    if ((status & USART_SR_TXE) && (USART1->CR1 & USART_CR1_TXEIE)) {
        if (console_tx_tail != console_tx_head) {
            USART1->DR = console_tx[console_tx_tail];
            console_tx_tail = (console_tx_tail + 1) % sizeof(console_tx);
        } else {
            USART1->CR1 &= ~USART_CR1_TXEIE;
        }
    }
    if (status & (USART_SR_RXNE | USART_SR_ORE | USART_SR_FE | USART_SR_NE)) {
        uint8_t b = USART1->DR;
        unsigned next = (console_head + 1) % sizeof(console_rx);
        if ((status & (USART_SR_ORE | USART_SR_FE | USART_SR_NE)) || next == console_tail)
            console_overflow = true;
        else {
            console_rx[console_head] = b;
            console_head = next;
        }
    }
}
void gpio_init(uint pin) {
    if (pin < 30)
        mode(pins[pin].port, pins[pin].bit, 0, 0);
}
void gpio_set_dir(uint pin, bool out) {
    if (pin < 30) {
        if (pin == 14 || pin == 15)
            pins[pin].port->OTYPER |= 1UL << pins[pin].bit;
        mode(pins[pin].port, pins[pin].bit, out ? 1 : 0, 0);
    }
}
void gpio_put(uint pin, bool high) {
    if (pin < 30)
        pins[pin].port->BSRR = 1UL << (pins[pin].bit + (high ? 0 : 16));
}
bool gpio_get(uint pin) {
    return pin < 30 && (pins[pin].port->IDR & (1UL << pins[pin].bit));
}
void gpio_pull_up(uint pin) {
    if (pin < 30) {
        pin_t p = pins[pin];
        p.port->PUPDR = (p.port->PUPDR & ~(3UL << (p.bit * 2))) | (1UL << (p.bit * 2));
    }
}
void gpio_disable_pulls(uint pin) {
    if (pin < 30)
        pins[pin].port->PUPDR &= ~(3UL << (pins[pin].bit * 2));
}
void gpio_set_function(uint pin, uint function) {
    if (pin >= 30)
        return;
    pin_t p = pins[pin];
    if (function == GPIO_FUNC_SIO || function == GPIO_FUNC_NULL) {
        mode(p.port, p.bit, 0, 0);
        return;
    }
    unsigned af = 0;
    if (function == GPIO_FUNC_UART)
        af = pin < 2 ? 7 : 8;
    if (function == GPIO_FUNC_I2C) {
        af = 4;
        p.port->OTYPER |= 1UL << p.bit;
    }
    if (function == GPIO_FUNC_PWM)
        af = 2;
    mode(p.port, p.bit, 2, af);
}
absolute_time_t get_absolute_time(void) {
    uint32_t first, second, cycles;
    do {
        first = ticks;
        cycles = SysTick->VAL;
        second = ticks;
    } while (first != second);
    return (uint64_t)first * 1000 + (15999 - cycles) / 16;
}
uint32_t to_ms_since_boot(absolute_time_t t) {
    return (uint32_t)(t / 1000);
}
absolute_time_t make_timeout_time_us(uint64_t n) {
    return get_absolute_time() + n;
}
void busy_wait_us(uint64_t n) {
    absolute_time_t end = get_absolute_time() + n;
    while (get_absolute_time() < end) {
    }
}
void sleep_us(uint64_t n) {
    busy_wait_us(n);
}
void sleep_ms(uint32_t n) {
    uint32_t start = ticks;
    while (ticks - start < n)
        platform_poll();
}
void tight_loop_contents(void) {
    platform_poll();
}
uint32_t save_and_disable_interrupts(void) {
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    return saved;
}
void restore_interrupts(uint32_t saved) {
    __set_PRIMASK(saved);
}
uint uart_init(uart_inst_t *u, uint baud) {
    if (!baud)
        return 0;
    if (u == USART3)
        RCC->APB1ENR |= RCC_APB1ENR_USART3EN;
    else if (u == UART4)
        RCC->APB1ENR |= RCC_APB1ENR_UART4EN;
    u->CR1 = 0;
    u->BRR = (16000000UL + baud / 2) / baud;
    u->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
    return 16000000UL / u->BRR;
}
void uart_deinit(uart_inst_t *u) {
    u->CR1 = 0;
}
bool uart_is_enabled(uart_inst_t *u) {
    return (u->CR1 & USART_CR1_UE) != 0;
}
bool uart_is_readable(uart_inst_t *u) {
    return (u->SR & USART_SR_RXNE) != 0;
}
char uart_getc(uart_inst_t *u) {
    return (char)u->DR;
}
void uart_putc(uart_inst_t *u, char ch) {
    uint32_t start = ticks;
    while (!(u->SR & USART_SR_TXE))
        if (ticks - start > 5)
            return;
    u->DR = (uint8_t)ch;
}
void uart_set_format(uart_inst_t *u, uint data, uint stop, uint parity) {
    (void)data;
    (void)stop;
    (void)parity;
    u->CR2 = 0;
}
void uart_set_irq_enables(uart_inst_t *u, bool rx, bool tx) {
    u->CR1 = (u->CR1 & ~(USART_CR1_RXNEIE | USART_CR1_TXEIE)) | (rx ? USART_CR1_RXNEIE : 0) |
             (tx ? USART_CR1_TXEIE : 0);
}
void irq_set_exclusive_handler(uint irq, void (*handler)(void)) {
    if (irq == UART4_IRQn)
        input_irq = handler;
}
void irq_set_enabled(uint irq, bool enabled) {
    if (enabled)
        NVIC_EnableIRQ((IRQn_Type)irq);
    else
        NVIC_DisableIRQ((IRQn_Type)irq);
}
void stdio_init_all(void) {
    RCC->AHB1ENR |= 0x1f;
    (void)RCC->AHB1ENR;
    /* HSI 16 MHz, APB1/APB2 undivided. */
    if (RCC->CFGR & (RCC_CFGR_SWS | RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2))
        for (;;) {
        }
    SysTick_Config(16000);
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    USART1->BRR = 139;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;
    mode(GPIOA, 9, 2, 7);
    mode(GPIOA, 10, 2, 7);
    NVIC_EnableIRQ(USART1_IRQn);
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
    USART2->BRR = 139;
    /* No peripheral query path. Only position and stop commands use USART2. */
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE;
    mode(GPIOA, 2, 2, 7);
    setvbuf(stdout, NULL, _IONBF, 0);
    watchdog_shadow.reason = RCC->CSR;
    usb_console_init();
}
int getchar_timeout_us(uint32_t timeout) {
    (void)timeout;
    int usb = usb_console_read();
    if (usb >= 0)
        return usb;
    if (console_overflow) {
        console_tail = console_head;
        console_overflow = false;
        return -2;
    }
    if (console_head == console_tail)
        return PICO_ERROR_TIMEOUT;
    int ch = console_rx[console_tail];
    console_tail = (console_tail + 1) % sizeof(console_rx);
    return ch;
}
int _write(int fd, char *data, int size) {
    (void)fd;
    usb_console_write(data, (size_t)size);
    for (int i = 0; i < size; i++) {
        unsigned next = (console_tx_head + 1) % sizeof(console_tx);
        if (next == console_tx_tail) {
            console_tx_dropped += (uint32_t)(size - i);
            break;
        }
        console_tx[console_tx_head] = (uint8_t)data[i];
        console_tx_head = next;
    }
    USART1->CR1 |= USART_CR1_TXEIE;
    return size;
}
int _read(int fd, char *data, int size) {
    (void)fd;
    if (size < 1)
        return 0;
    int ch = getchar_timeout_us(0);
    if (ch < 0)
        return 0;
    data[0] = (char)ch;
    return 1;
}
int _fstat(int fd, struct stat *s) {
    (void)fd;
    s->st_mode = S_IFCHR;
    return 0;
}
int _isatty(int fd) {
    (void)fd;
    return 1;
}
void *_sbrk(ptrdiff_t n) {
    extern char _ebss;
    static char *end;
    if (!end)
        end = &_ebss;
    if (n < 0 || end + n > (char *)0x2001c000) {
        errno = ENOMEM;
        return (void *)-1;
    }
    char *old = end;
    end += n;
    return old;
}
bool platform_motion_allowed(void) {
    return BOARD_MOTION_ENABLED != 0;
}
bool platform_servo_start(const uint8_t *data, size_t size) {
    if (!platform_motion_allowed() || servo_active || !size || size > sizeof(servo_tx))
        return false;
    memcpy(servo_tx, data, size);
    DMA1_Stream6->CR = 0;
    while (DMA1_Stream6->CR & DMA_SxCR_EN) {
    }
    DMA1->HIFCR = 0x3dUL << 16;
    DMA1_Stream6->PAR = (uint32_t)&USART2->DR;
    DMA1_Stream6->M0AR = (uint32_t)servo_tx;
    DMA1_Stream6->NDTR = size;
    DMA1_Stream6->CR = (4UL << DMA_SxCR_CHSEL_Pos) | DMA_SxCR_MINC | DMA_SxCR_DIR_0;
    USART2->SR &= ~USART_SR_TC;
    USART2->CR3 |= USART_CR3_DMAT;
    servo_active = true;
    DMA1_Stream6->CR |= DMA_SxCR_EN;
    return true;
}
int platform_servo_state(void) {
    if (!servo_active)
        return 0;
    if (DMA1->HISR & (DMA_HISR_TEIF6 | DMA_HISR_DMEIF6 | DMA_HISR_FEIF6))
        return -1;
    if (DMA1_Stream6->NDTR || !(USART2->SR & USART_SR_TC))
        return 1;
    USART2->CR3 &= ~USART_CR3_DMAT;
    DMA1_Stream6->CR &= ~DMA_SxCR_EN;
    servo_active = false;
    return 0;
}
void platform_servo_abort(void) {
    USART2->CR3 &= ~USART_CR3_DMAT;
    DMA1_Stream6->CR &= ~DMA_SxCR_EN;
    while (DMA1_Stream6->CR & DMA_SxCR_EN) {
    }
    uint32_t start = ticks;
    while (!(USART2->SR & USART_SR_TC) && ticks - start < 2) {
    }
    servo_active = false;
}
void platform_poll(void) {
    servo_backend_poll();
    usb_console_poll();
}
uint i2c_init(i2c_inst_t *i, uint baud) {
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
    i->CR1 = I2C_CR1_SWRST;
    i->CR1 = 0;
    i->CR2 = 16;
    i->CCR = baud > 100000 ? (I2C_CCR_FS | 14) : 80;
    i->TRISE = baud > 100000 ? 5 : 17;
    i->CR1 = I2C_CR1_PE;
    gpio_set_function(14, GPIO_FUNC_I2C);
    gpio_set_function(15, GPIO_FUNC_I2C);
    return baud;
}
void i2c_deinit(i2c_inst_t *i) {
    i->CR1 = 0;
}
static bool i2c_wait(i2c_inst_t *i, uint32_t flag, absolute_time_t end) {
    while (!(i->SR1 & flag)) {
        if ((i->SR1 & (I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO)) || get_absolute_time() >= end) {
            i->CR1 |= I2C_CR1_STOP;
            i->SR1 &= ~(I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO);
            return false;
        }
    }
    return true;
}
static bool i2c_address(i2c_inst_t *i, uint8_t address, absolute_time_t end) {
    i->CR1 |= I2C_CR1_START;
    if (!i2c_wait(i, I2C_SR1_SB, end))
        return false;
    i->DR = address;
    return i2c_wait(i, I2C_SR1_ADDR, end);
}
int i2c_write_blocking_until(i2c_inst_t *i, uint8_t addr, const uint8_t *data, size_t n, bool hold,
                             absolute_time_t end) {
    if (!n || !i2c_address(i, addr << 1, end))
        return -1;
    (void)i->SR1;
    (void)i->SR2;
    for (size_t k = 0; k < n; k++) {
        if (!i2c_wait(i, I2C_SR1_TXE, end))
            return -1;
        i->DR = data[k];
    }
    if (!i2c_wait(i, I2C_SR1_BTF, end))
        return -1;
    if (!hold) {
        i->CR1 |= I2C_CR1_STOP;
    }
    return (int)n;
}
int i2c_read_blocking_until(i2c_inst_t *i, uint8_t addr, uint8_t *data, size_t n, bool hold,
                            absolute_time_t end) {
    /* F4 reference manual EV6/EV7 sequences for 1, 2 and N bytes. */
    if (!n)
        return -1;
    i->CR1 = (i->CR1 & ~I2C_CR1_POS) | I2C_CR1_ACK;
    if (!i2c_address(i, (addr << 1) | 1, end))
        return -1;
    if (n == 1) {
        uint32_t irq = save_and_disable_interrupts();
        i->CR1 &= ~I2C_CR1_ACK;
        (void)i->SR1;
        (void)i->SR2;
        if (!hold) {
            i->CR1 |= I2C_CR1_STOP;
        }
        restore_interrupts(irq);
        if (!i2c_wait(i, I2C_SR1_RXNE, end)) {
            return -1;
        }
        data[0] = i->DR;
    } else if (n == 2) {
        i->CR1 |= I2C_CR1_POS;
        uint32_t irq = save_and_disable_interrupts();
        (void)i->SR1;
        (void)i->SR2;
        i->CR1 &= ~I2C_CR1_ACK;
        restore_interrupts(irq);
        if (!i2c_wait(i, I2C_SR1_BTF, end))
            return -1;
        irq = save_and_disable_interrupts();
        if (!hold)
            i->CR1 |= I2C_CR1_STOP;
        data[0] = i->DR;
        data[1] = i->DR;
        restore_interrupts(irq);
    } else {
        (void)i->SR1;
        (void)i->SR2;
        size_t k = 0;
        while (n - k > 3) {
            if (!i2c_wait(i, I2C_SR1_RXNE, end))
                return -1;
            data[k++] = i->DR;
        }
        if (!i2c_wait(i, I2C_SR1_BTF, end)) {
            return -1;
        }
        i->CR1 &= ~I2C_CR1_ACK;
        uint32_t irq = save_and_disable_interrupts();
        data[k++] = i->DR;
        restore_interrupts(irq);
        if (!i2c_wait(i, I2C_SR1_BTF, end)) {
            return -1;
        }
        irq = save_and_disable_interrupts();
        if (!hold) {
            i->CR1 |= I2C_CR1_STOP;
        }
        data[k++] = i->DR;
        restore_interrupts(irq);
        if (!i2c_wait(i, I2C_SR1_RXNE, end)) {
            return -1;
        }
        data[k] = i->DR;
    }
    i->CR1 &= ~I2C_CR1_POS;
    i->CR1 |= I2C_CR1_ACK;
    return (int)n;
}
static uint adc_channel = 14;
void adc_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    ADC1->CR2 = ADC_CR2_ADON;
}
void adc_gpio_init(uint pin) {
    if (pin < 30)
        mode(pins[pin].port, pins[pin].bit, 3, 0);
}
void adc_select_input(uint input) {
    adc_channel = input == 0 ? 12 : input == 1 ? 13 : 14;
}
uint16_t adc_read(void) {
    ADC1->SQR1 = 0;
    ADC1->SQR3 = adc_channel;
    ADC1->SMPR1 |= 7UL << ((adc_channel - 10) * 3);
    ADC1->CR2 |= ADC_CR2_SWSTART;
    uint32_t start = ticks;
    while (!(ADC1->SR & ADC_SR_EOC))
        if (ticks - start > 5)
            return 0;
    return ADC1->DR;
}
uint pwm_gpio_to_slice_num(uint pin) {
    return pin == 13 ? 6 : 1;
}
uint pwm_gpio_to_channel(uint pin) {
    return pin == 3 ? 1 : 0;
}
static TIM_TypeDef *timer(uint slice) {
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN | RCC_APB1ENR_TIM4EN;
    (void)RCC->APB1ENR;
    return slice == 6 ? TIM4 : TIM3;
}
void pwm_set_wrap(uint slice, uint16_t wrap) {
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN | RCC_APB1ENR_TIM4EN;
    TIM_TypeDef *t = timer(slice);
    t->PSC = slice == 6 ? 1 : 0;
    t->ARR = wrap;
    t->EGR = TIM_EGR_UG;
}
void pwm_set_chan_level(uint slice, uint channel, uint16_t level) {
    TIM_TypeDef *t = timer(slice);
    t->CCMR1 = (6UL << 4) | TIM_CCMR1_OC1PE | (6UL << 12) | TIM_CCMR1_OC2PE;
    t->CCER = TIM_CCER_CC1E | TIM_CCER_CC2E;
    if (channel)
        t->CCR2 = level;
    else
        t->CCR1 = level;
}
void pwm_set_clkdiv(uint slice, float divider) {
    (void)divider;
    timer(slice)->PSC = 1;
}
void pwm_set_enabled(uint slice, bool enabled) {
    if (enabled)
        timer(slice)->CR1 |= TIM_CR1_CEN;
    else
        timer(slice)->CR1 &= ~TIM_CR1_CEN;
}
void watchdog_enable(uint32_t ms, bool pause) {
    (void)pause;
    RCC->CSR |= RCC_CSR_LSION;
    IWDG->KR = 0x5555;
    IWDG->PR = 6;
    IWDG->RLR = (ms * 125U / 1000U) - 1;
    IWDG->KR = 0xaaaa;
    IWDG->KR = 0xcccc;
}
__attribute__((section(".ramfunc"), noinline)) void watchdog_update(void) {
    IWDG->KR = 0xaaaa;
}
__attribute__((section(".ramfunc"), noinline)) static void flash_ready(void) {
    while (FLASH->SR & FLASH_SR_BSY)
        watchdog_update();
}
__attribute__((section(".ramfunc"), noinline)) static void flash_unlock(void) {
    if (FLASH->CR & FLASH_CR_LOCK) {
        FLASH->KEYR = 0x45670123;
        FLASH->KEYR = 0xcdef89ab;
    }
    FLASH->SR = FLASH_SR_EOP | FLASH_SR_OPERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR |
                FLASH_SR_PGPERR | FLASH_SR_PGSERR;
}
__attribute__((section(".ramfunc"), noinline)) void flash_range_erase(uint32_t offset, size_t size) {
    (void)size;
    if (offset < 0xa0000 || offset > 0xe0000 || offset % 0x20000)
        return;
    flash_unlock();
    flash_ready();
    unsigned sector = 9 + (offset - 0xa0000) / 0x20000;
    FLASH->CR = (FLASH->CR & ~(FLASH_CR_SNB | FLASH_CR_PSIZE)) | FLASH_CR_SER | (sector << 3) |
                FLASH_CR_PSIZE_1;
    FLASH->CR |= FLASH_CR_STRT;
    flash_ready();
    FLASH->CR &= ~FLASH_CR_SER;
    FLASH->CR |= FLASH_CR_LOCK;
}
__attribute__((section(".ramfunc"), noinline)) void flash_range_program(uint32_t offset, const uint8_t *data, size_t size) {
    if (offset < 0xa0000 || offset + size > 0x100000 || offset % 4 || size % 4)
        return;
    flash_unlock();
    flash_ready();
    FLASH->CR = (FLASH->CR & ~FLASH_CR_PSIZE) | FLASH_CR_PSIZE_1 | FLASH_CR_PG;
    for (size_t n = 0; n < size; n += 4) {
        uint32_t word;
        memcpy(&word, data + n, 4);
        *(volatile uint32_t *)(XIP_BASE + offset + n) = word;
        flash_ready();
    }
    FLASH->CR &= ~FLASH_CR_PG;
    FLASH->CR |= FLASH_CR_LOCK;
    FLASH->ACR &= ~(FLASH_ACR_ICEN | FLASH_ACR_DCEN);
    FLASH->ACR |= FLASH_ACR_ICRST | FLASH_ACR_DCRST;
    FLASH->ACR &= ~(FLASH_ACR_ICRST | FLASH_ACR_DCRST);
    FLASH->ACR |= FLASH_ACR_ICEN | FLASH_ACR_DCEN;
}

int _close(int fd) {
    (void)fd;
    errno = EBADF;
    return -1;
}
int _getpid(void) {
    return 1;
}
int _kill(int pid, int sig) {
    (void)pid;
    (void)sig;
    errno = EINVAL;
    return -1;
}
int _lseek(int fd, int pos, int whence) {
    (void)fd;
    (void)pos;
    (void)whence;
    errno = ESPIPE;
    return -1;
}
