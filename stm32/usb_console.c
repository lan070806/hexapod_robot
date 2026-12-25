/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "board.h"
#include "platform.h"
#include "tusb.h"
#include <string.h>
uint32_t SystemCoreClock = 16000000UL;
static bool usb_ready;
uint32_t tusb_time_millis_api(void) {
    return platform_now_ms();
}
void OTG_FS_IRQHandler(void) {
    tud_int_handler(0);
}
bool usb_console_init(void) {
    /* A crystal-derived 48 MHz USB clock, independent of HSI CPU clock. */
    RCC->CR |= RCC_CR_HSEON;
    uint32_t start = platform_now_ms();
    while (!(RCC->CR & RCC_CR_HSERDY))
        if (platform_now_ms() - start > 100)
            return false;
    RCC->PLLCFGR = (BOARD_HSE_HZ / 1000000UL) | (192UL << 6) | (1UL << 16) |
                   RCC_PLLCFGR_PLLSRC_HSE | (4UL << 24);
    RCC->CR |= RCC_CR_PLLON;
    start = platform_now_ms();
    while (!(RCC->CR & RCC_CR_PLLRDY))
        if (platform_now_ms() - start > 100)
            return false;
    RCC->AHB2ENR |= RCC_AHB2ENR_OTGFSEN;
    GPIOA->MODER = (GPIOA->MODER & ~((3UL << 22) | (3UL << 24))) | (2UL << 22) | (2UL << 24);
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~((15UL << 12) | (15UL << 16))) | (10UL << 12) | (10UL << 16);
    GPIOA->OSPEEDR |= (3UL << 22) | (3UL << 24);
    tud_configure_dwc2_t cfg = CFG_TUD_CONFIGURE_DWC2_DEFAULT;
    cfg.vbus_sensing = false;
    tud_configure(0, TUD_CFGID_DWC2, &cfg);
    const tusb_rhport_init_t init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_FULL};
    usb_ready = tusb_init(0, &init);
    return usb_ready;
}
void usb_console_poll(void) {
    if (usb_ready)
        tud_task();
}
int usb_console_read(void) {
    usb_console_poll();
    return usb_ready && tud_cdc_available() ? tud_cdc_read_char() : -1;
}
void usb_console_write(const char *data, size_t size) {
    if (!usb_ready || !tud_cdc_connected())
        return;
    uint32_t start = platform_now_ms();
    while (size && platform_now_ms() - start < 5) {
        uint32_t count = tud_cdc_write(data, size);
        data += count;
        size -= count;
        tud_cdc_write_flush();
        tud_task();
    }
}
static const tusb_desc_device_t device = {.bLength = sizeof(tusb_desc_device_t),
                                          .bDescriptorType = TUSB_DESC_DEVICE,
                                          .bcdUSB = 0x0200,
                                          .bDeviceClass = TUSB_CLASS_MISC,
                                          .bDeviceSubClass = MISC_SUBCLASS_COMMON,
                                          .bDeviceProtocol = MISC_PROTOCOL_IAD,
                                          .bMaxPacketSize0 = 64,
                                          .idVendor = 0xcafe,
                                          .idProduct = 0x4001,
                                          .bcdDevice = 0x0100,
                                          .iManufacturer = 1,
                                          .iProduct = 2,
                                          .iSerialNumber = 3,
                                          .bNumConfigurations = 1};
uint8_t const *tud_descriptor_device_cb(void) {
    return (const uint8_t *)&device;
}
static const uint8_t configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN, 0, 100),
    TUD_CDC_DESCRIPTOR(0, 4, 0x81, 8, 0x02, 0x82, 64)};
uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return configuration;
}
uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t language) {
    (void)language;
    static uint16_t text[64];
    static const char *const strings[] = {"", "Hexapod development", "F407 Hexapod CDC", "F407-ZP",
                                          "Console"};
    if (!index) {
        text[0] = 0x0304;
        text[1] = 0x0409;
        return text;
    }
    if (index >= sizeof(strings) / sizeof(strings[0]))
        return NULL;
    unsigned size = (unsigned)strlen(strings[index]);
    text[0] = (uint16_t)(0x0300 | (2 + size * 2));
    for (unsigned i = 0; i < size; ++i)
        text[i + 1] = (uint8_t)strings[index][i];
    return text;
}
