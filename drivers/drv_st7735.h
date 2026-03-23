/*
 * File      : drv_st7735.h
 * KMR 1.8" SPI TFT Display Driver (128x160, ST7735R controller)
 *
 * KMR MODULE PINOUT (left to right):
 *   LED-    -> GND              (backlight ground)
 *   LED+    -> 3.3V             (backlight power)
 *   SD_CS   -> (not used)       (SD card chip select)
 *   MOSI    -> (not used)       (SD card data)
 *   MISO    -> (not used)       (SD card data out)
 *   SCK     -> (not used)       (SD card clock)
 *   CS      -> PC0              (DISPLAY chip select)
 *   SCL     -> PA5  (SPI1_SCK)  (DISPLAY clock)
 *   SDA     -> PA7  (SPI1_MOSI) (DISPLAY data in)
 *   AO      -> PC1              (DISPLAY data/command, aka DC/RS)
 *   RESET   -> PC2              (DISPLAY hardware reset)
 *   VCC     -> 3.3V
 *   GND     -> GND
 *
 * IMPORTANT: The MOSI/MISO/SCK pins on the module are for SD card ONLY!
 *            The DISPLAY uses SCL (clock) and SDA (data) pins.
 */

#ifndef DRV_ST7735_H__
#define DRV_ST7735_H__

#include <stdint.h>

/* Display dimensions */
#define ST7735_WIDTH    128
#define ST7735_HEIGHT   160

/* Column/Row offset for KMR 1.8" module (varies by module) */
#define ST7735_XSTART   2
#define ST7735_YSTART   1

/* Control pins on GPIOC */
#define ST7735_CS_PIN      GPIO_Pin_0    /* PC0 - Chip Select */
#define ST7735_DC_PIN      GPIO_Pin_1    /* PC1 - AO (Data/Command) */
#define ST7735_RST_PIN     GPIO_Pin_2    /* PC2 - Reset */

/* Color definitions (RGB565 16-bit) */
#define COLOR_BLACK       0x0000
#define COLOR_RED         0xF800
#define COLOR_GREEN       0x07E0
#define COLOR_BLUE        0x001F
#define COLOR_WHITE       0xFFFF
#define COLOR_CYAN        0x07FF
#define COLOR_MAGENTA     0xF81F
#define COLOR_YELLOW      0xFFE0
#define COLOR_GRAY        0x8410

/* ST7735 Commands */
#define ST7735_NOP        0x00
#define ST7735_SWRESET    0x01
#define ST7735_SLPIN      0x10
#define ST7735_SLPOUT     0x11
#define ST7735_PTLON      0x12
#define ST7735_NORON      0x13
#define ST7735_INVOFF     0x20
#define ST7735_INVON      0x21
#define ST7735_DISPOFF    0x28
#define ST7735_DISPON     0x29
#define ST7735_CASET      0x2A
#define ST7735_RASET      0x2B
#define ST7735_RAMWR      0x2C
#define ST7735_COLMOD     0x3A
#define ST7735_MADCTL     0x36
#define ST7735_FRMCTR1    0xB1
#define ST7735_FRMCTR2    0xB2
#define ST7735_FRMCTR3    0xB3
#define ST7735_INVCTR     0xB4
#define ST7735_PWCTR1     0xC0
#define ST7735_PWCTR2     0xC1
#define ST7735_PWCTR3     0xC2
#define ST7735_PWCTR4     0xC3
#define ST7735_PWCTR5     0xC4
#define ST7735_VMCTR1     0xC5
#define ST7735_GMCTRP1    0xE0
#define ST7735_GMCTRN1    0xE1

/* Function prototypes */
int  st7735_init(void);
void st7735_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void st7735_draw_pixel(uint16_t x, uint16_t y, uint16_t color);
void st7735_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void st7735_fill_screen(uint16_t color);
void st7735_draw_line(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color);
void st7735_draw_h_line(uint16_t x, uint16_t y, uint16_t length, uint16_t color);
void st7735_draw_v_line(uint16_t x, uint16_t y, uint16_t length, uint16_t color);
void st7735_display_on(void);
void st7735_display_off(void);

/* Waveform display */
void st7735_plot_waveform(const uint16_t *samples, uint16_t num_samples,
                          uint16_t color, uint16_t bg_color);

/* Text rendering (5x7 font) */
void st7735_draw_char(uint16_t x, uint16_t y, char c, uint16_t color, uint16_t bg);
void st7735_draw_string(uint16_t x, uint16_t y, const char *str, uint16_t color, uint16_t bg);

#endif
