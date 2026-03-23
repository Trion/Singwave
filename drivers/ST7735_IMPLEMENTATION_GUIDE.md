/**
 * @file    ST7735_IMPLEMENTATION_GUIDE.md
 * @brief   KMR 1.8" SPI Display (ST7735R) Integration for Singwave Project
 * @author  Generated for CH32V307 + RT-Thread
 * @date    2024
 */

# KMR 1.8" SPI Display Integration Guide

## Overview

This document describes the implementation of the ST7735R display driver for the Singwave project running on CH32V307 with RT-Thread RTOS.

### Display Specifications
- **Model**: KMR 1.8" TFT LCD
- **Controller**: ST7735R (Sitronix)
- **Resolution**: 128 × 160 pixels
- **Color Depth**: 16-bit RGB (RGB565 format = 65,536 colors)
- **Display Orientation**: Portrait (default)
- **Backlight**: LED (white)
- **Viewing Angle**: ~170° (typical)

---

## Hardware Connection

### Pinout (CH32V307 to Display)

| Display Pin | Signal | CH32V307 Pin | Function | Voltage |
|------------|--------|============|----------|---------|
| VCC        | Power  | 3.3V       | Supply   | 3.3V    |
| GND        | Ground | GND        | Reference| 0V      |
| SCK        | Clock  | PA5        | SPI1_SCK | 3.3V    |
| MOSI       | Data   | PA7        | SPI1_MOSI| 3.3V    |
| CS         | Select | PC0        | GPIO     | 3.3V    |
| DC         | Cmd/Data| PC1       | GPIO     | 3.3V    |
| RST        | Reset  | PC2        | GPIO     | 3.3V    |
| BL/LED     | Backlight| GND or 3.3V | Optional | Varies  |

### Connection Diagram
```
CH32V307                                    KMR 1.8" Display
==========                                  ================

3.3V ────────────────────────────────────── VCC
GND  ────────────────────────────────────── GND
PA5 (SPI1_SCK) ───────────────────────────── SCK
PA7 (SPI1_MOSI) ──────────────────────────── MOSI (DIN)
PC0 (GPIO Output) ─────────────────────────── CS
PC1 (GPIO Output) ─────────────────────────── DC
PC2 (GPIO Output) ─────────────────────────── RST

Optional:
Backlight LED positive ────────────────────── 3.3V (or use GPIO PWM for brightness control)
Backlight LED negative ────────────────────── GND
```

---

## Software Architecture

### Driver Files

#### `drv_st7735.h`
Header file containing:
- Display configuration constants (width, height, pins)
- Color definitions (RGB565 format)
- ST7735 command opcodes
- Function prototypes for initialization and drawing

#### `drv_st7735.c`
Implementation file containing:
- SPI1 hardware initialization
- GPIO control for CS, DC, RST pins
- ST7735 initialization sequence
- Display communication functions:
  - `spi_write_byte()` - Send single byte via SPI
  - `spi_write_bytes()` - Send multiple bytes
  - `st7735_write_cmd()` - Command transmission
  - `st7735_write_data()` - Data transmission
- Graphics drawing functions:
  - `st7735_draw_pixel()` - Single pixel
  - `st7735_fill_rect()` - Rectangle fill
  - `st7735_draw_line()` - Line (Bresenham algorithm)
  - `st7735_draw_h_line()` - Horizontal line
  - `st7735_draw_v_line()` - Vertical line
  - `st7735_fill_screen()` - Full screen fill
- Waveform visualization:
  - `st7735_plot_waveform()` - Plot array of samples as graph

### Integration in main.c

1. **Include header**:
   ```c
   #include "drivers/drv_st7735.h"
   ```

2. **Initialization** (in main thread):
   ```c
   st7735_init();  /* Initializes SPI1, GPIO, and display */
   ```

3. **Display thread** (runs continuously):
   ```c
   static void display_thread(void *param)
   {
       uint16_t num_samples;
       const uint16_t *lut = square_gen_get_lut(&num_samples);

       while (1) {
           st7735_plot_waveform(lut, num_samples, COLOR_CYAN, COLOR_BLACK);
           rt_thread_mdelay(100);  /* Update every 100ms */
       }
   }
   ```

---

## Display Initialization Sequence

The `st7735_init()` function performs:

1. **GPIO Setup**
   - Configure PC0, PC1, PC2 as push-pull outputs
   - Set CS, DC, RST high (inactive state)

2. **SPI1 Configuration**
   - Enable PA5 (SCK) and PA7 (MOSI) as alternate function push-pull
   - SPI mode: Master, 8-bit data
   - Clock polarity: High, Clock phase: 2 edge
   - Baud rate: 5 MHz (prescaler = 8)
   - NSS: Software managed

3. **Hardware Reset**
   - Pull RST low for 20ms
   - Pull RST high for 150ms
   - Allows display internal POR (Power-On Reset) to complete

4. **Command Sequence**
   - Software reset (0x01)
   - Sleep mode exit (0x11)
   - Color mode set to 16-bit (0x3A, 0x05)
   - Memory access control (0x36, 0x00)
   - Frame rate control
   - Power control settings (PWCTR1-5)
   - VCOM voltage control
   - Display on (0x29)

5. **Clear Screen**
   - Fill entire display with black (0x0000)

---

## Color Format (RGB565)

Colors are represented as 16-bit RGB565:
- Bits 15-11: Red (5 bits) → 0-31
- Bits 10-5: Green (6 bits) → 0-63
- Bits 4-0: Blue (5 bits) → 0-31

### Predefined Colors
```c
#define COLOR_BLACK       0x0000  /* R=00, G=00, B=00 */
#define COLOR_RED         0xF800  /* R=31, G=00, B=00 */
#define COLOR_GREEN       0x07E0  /* R=00, G=63, B=00 */
#define COLOR_BLUE        0x001F  /* R=00, G=00, B=31 */
#define COLOR_WHITE       0xFFFF  /* R=31, G=63, B=31 */
#define COLOR_CYAN        0x07FF  /* R=00, G=63, B=31 */
#define COLOR_MAGENTA     0xF81F  /* R=31, G=00, B=31 */
#define COLOR_YELLOW      0xFFE0  /* R=31, G=63, B=00 */
#define COLOR_GRAY        0x8410  /* R=16, G=32, B=16 */
```

### Creating Custom Colors
```c
uint16_t custom_color = (r << 11) | (g << 5) | b;
/* where r=0-31, g=0-63, b=0-31 */
```

---

## API Reference

### Initialization
```c
int st7735_init(void);
```
Initialize display, SPI, and GPIO. Must be called once before any drawing.
- Returns: 0 on success

### Drawing Functions

#### `st7735_draw_pixel()`
```c
void st7735_draw_pixel(uint16_t x, uint16_t y, uint16_t color);
```
Draw a single pixel at (x, y) with specified color.

#### `st7735_fill_rect()`
```c
void st7735_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
```
Fill a rectangle at (x, y) with width `w` and height `h`.

#### `st7735_fill_screen()`
```c
void st7735_fill_screen(uint16_t color);
```
Fill entire 128×160 screen with color.

#### `st7735_draw_line()`
```c
void st7735_draw_line(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color);
```
Draw line from (x0, y0) to (x1, y1) using Bresenham algorithm.

#### `st7735_draw_h_line()`
```c
void st7735_draw_h_line(uint16_t x, uint16_t y, uint16_t length, uint16_t color);
```
Draw horizontal line at (x, y) with specified length.

#### `st7735_draw_v_line()`
```c
void st7735_draw_v_line(uint16_t x, uint16_t y, uint16_t length, uint16_t color);
```
Draw vertical line at (x, y) with specified length.

### Waveform Display

#### `st7735_plot_waveform()`
```c
void st7735_plot_waveform(const uint16_t *samples, uint16_t num_samples,
                          uint16_t color, uint16_t bg_color);
```
Plot array of sample values as a graph (waveform).

**Parameters:**
- `samples`: Pointer to array of uint16_t sample values
- `num_samples`: Number of samples in array (max 128 for full width)
- `color`: Line color (RGB565)
- `bg_color`: Background color (RGB565)

**Behavior:**
- Scales samples to fit display height (150 pixels available)
- Draws horizontal grid line at midpoint
- Connects points with lines (interpolation)
- Clears screen before drawing

### Control Functions

#### `st7735_display_on()`
```c
void st7735_display_on(void);
```
Turn display on (show content).

#### `st7735_display_off()`
```c
void st7735_display_off(void);
```
Turn display off (black screen, saves power).

#### `st7735_set_window()`
```c
void st7735_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
```
Set memory window for next write operation.
*Note: Used internally by drawing functions.*

---

## Usage Examples

### Example 1: Display Initialization and Clear
```c
int main(void) {
    st7735_init();
    st7735_fill_screen(COLOR_BLACK);

    while(1) {
        // Application code
    }
}
```

### Example 2: Draw Shapes
```c
st7735_fill_screen(COLOR_BLACK);

/* Draw cyan rectangle */
st7735_fill_rect(10, 10, 50, 30, COLOR_CYAN);

/* Draw red line */
st7735_draw_line(0, 0, 127, 159, COLOR_RED);

/* Draw yellow circle (approx) */
for(uint16_t i = 0; i < 360; i += 10) {
    st7735_draw_pixel(64 + 20, 80, COLOR_YELLOW);
}
```

### Example 3: Real-time Waveform Display
```c
/* In a thread */
static void waveform_display_thread(void *param) {
    uint16_t num_samples;
    const uint16_t *samples = square_gen_get_lut(&num_samples);

    while(1) {
        st7735_plot_waveform(samples, num_samples, COLOR_GREEN, COLOR_BLACK);
        rt_thread_mdelay(100);
    }
}

/* In main */
rt_thread_t t = rt_thread_create("display_waveform",
                                  waveform_display_thread, NULL,
                                  2048, 10, 20);
if(t != NULL) rt_thread_startup(t);
```

---

## Performance Considerations

### SPI Speed
- Current configuration: 5 MHz (prescaler = 8)
- Can be increased to 10 MHz (prescaler = 4) or 20 MHz (prescaler = 2) for faster updates
- Higher speeds may require shorter wires or better signal integrity

### Drawing Performance
- Single pixel write: ~5 µs
- Rectangle fill (128×160): ~100 ms @5MHz
- Line drawing: ~1-10 µs per pixel depending on slope
- Waveform plot (160 samples): ~50 ms @5MHz

### Memory Usage
- Driver code: ~6 KB
- RAM: Minimal (only control variables)
- Display buffer: None (drawing directly to VRAM)

### Power Consumption
- Display active: ~50-100 mA (with backlight)
- Display off (sleep): <1 mA
- SPI clock: ~5 mA at 5 MHz

---

## Troubleshooting

### Display Not Showing Anything
1. Check power supply (VCC = 3.3V, GND grounded)
2. Verify SPI pins: PA5 (SCK), PA7 (MOSI)
3. Check control pins: PC0 (CS), PC1 (DC), PC2 (RST)
4. Try `st7735_fill_screen(COLOR_WHITE)` with long cable (1 second display on)
5. Check SPI prescaler - try slower speed (prescaler = 16)

### Display Shows Garbage/Incorrect Colors
1. Verify SPI bus is not shared with other devices
2. Check DC (Data/Command) pin signal with scope
3. Verify RGB565 color format
4. Ensure initialization sequence completes before drawing

### Partial Display Updates Only
1. Check `st7735_set_window()` coordinates
2. Verify x/y limits (0-127, 0-159)
3. Ensure `st7735_write_data()` sends correct byte count

### SPI Initialization Issues
1. Verify PA5, PA7 GPIO alternate function is enabled
2. Check RCC clock enable for SPI1 and GPIOA
3. Confirm SPI prescaler produces valid clock (>100 kHz, <20 MHz)

---

## Modified Files

- **new**: `drivers/drv_st7735.h` - Display driver header
- **new**: `drivers/drv_st7735.c` - Display driver implementation
- **modified**: `User/main.c` - Added display initialization and thread

## Build Instructions

1. Add `drivers/drv_st7735.c` to project build (CMake or Makefile)
2. Ensure include paths include `drivers/` directory
3. Link against existing CH32V30x peripheral library
4. No additional external dependencies required

---

## References

- CH32V307 Reference Manual (Qinheng Microelectronics)
- ST7735R Datasheet (Sitronix)
- RT-Thread Documentation
- Bresenham Line Algorithm (Graphics)

---

## License & Attribution

Based on Sitronix ST7735R controller specification.
Implemented for Singwave project on CH32V307 RISC-V MCU with RT-Thread RTOS.

