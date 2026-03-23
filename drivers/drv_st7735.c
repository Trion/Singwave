/*
 * File      : drv_st7735.c
 * KMR 1.8" SPI TFT Display Driver (ST7735R) - Fixed for KMR module
 *
 * Key fixes vs original:
 *   - SPI Mode 0 (CPOL=0, CPHA=0) — standard for ST7735
 *   - 2-line full duplex SPI (not 1-line TX)
 *   - CS stays LOW during command+data sequences
 *   - Column/row offset applied (KMR module: x+2, y+1)
 *   - Complete Adafruit-style init sequence with gamma
 *   - Slower SPI (prescaler 16) for reliable startup
 */

#include "ch32v30x.h"
#include "drv_st7735.h"
#include <rtthread.h>

/* ── low-level helpers ─────────────────────────────────────────────── */

#define CS_LOW()    GPIO_ResetBits(GPIOC, ST7735_CS_PIN)
#define CS_HIGH()   GPIO_SetBits(GPIOC, ST7735_CS_PIN)
#define DC_CMD()    GPIO_ResetBits(GPIOC, ST7735_DC_PIN)   /* AO=0 command */
#define DC_DATA()   GPIO_SetBits(GPIOC, ST7735_DC_PIN)     /* AO=1 data    */
#define RST_LOW()   GPIO_ResetBits(GPIOC, ST7735_RST_PIN)
#define RST_HIGH()  GPIO_SetBits(GPIOC, ST7735_RST_PIN)

static void spi_send(uint8_t byte)
{
    while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_TXE) == RESET);
    SPI_I2S_SendData(SPI1, byte);
    while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_BSY) == SET);
}

/* Send one command byte (CS must already be low) */
static void cmd(uint8_t c)
{
    DC_CMD();
    spi_send(c);
    DC_DATA();          /* leave in data mode — next bytes are data */
}

/* Send one data byte (CS must already be low, DC already high) */
static void dat(uint8_t d)
{
    spi_send(d);
}

/* Command + N data bytes, all inside one CS pulse */
static void cmd_data(uint8_t c, const uint8_t *d, uint16_t len)
{
    uint16_t i;
    CS_LOW();
    cmd(c);
    for (i = 0; i < len; i++)
        dat(d[i]);
    CS_HIGH();
}

/* Command with no data */
static void cmd_only(uint8_t c)
{
    CS_LOW();
    cmd(c);
    CS_HIGH();
}

/* ── GPIO init ─────────────────────────────────────────────────────── */

static void gpio_init(void)
{
    GPIO_InitTypeDef g = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);

    g.GPIO_Pin   = ST7735_CS_PIN | ST7735_DC_PIN | ST7735_RST_PIN;
    g.GPIO_Mode  = GPIO_Mode_Out_PP;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOC, &g);

    CS_HIGH();
    DC_DATA();
    RST_HIGH();
}

/* ── SPI1 init ─────────────────────────────────────────────────────── */

static void spi_init(void)
{
    GPIO_InitTypeDef g = {0};
    SPI_InitTypeDef  s = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_SPI1 | RCC_APB2Periph_GPIOA, ENABLE);

    /* PA5 = SCL (SPI1_SCK),  PA7 = SDA (SPI1_MOSI) */
    g.GPIO_Pin   = GPIO_Pin_5 | GPIO_Pin_7;
    g.GPIO_Mode  = GPIO_Mode_AF_PP;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &g);

    /* SPI Mode 0:  CPOL=0  CPHA=0  — idle-low, sample on rising edge */
    s.SPI_Direction         = SPI_Direction_2Lines_FullDuplex;
    s.SPI_Mode              = SPI_Mode_Master;
    s.SPI_DataSize          = SPI_DataSize_8b;
    s.SPI_CPOL              = SPI_CPOL_Low;
    s.SPI_CPHA              = SPI_CPHA_1Edge;
    s.SPI_NSS               = SPI_NSS_Soft;
    s.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_16;   /* safe ~3 MHz */
    s.SPI_FirstBit          = SPI_FirstBit_MSB;
    SPI_Init(SPI1, &s);
    SPI_Cmd(SPI1, ENABLE);
}

/* ── ST7735R init sequence (Adafruit-proven) ───────────────────────── */

static void st7735_init_sequence(void)
{
    /* Software reset */
    cmd_only(ST7735_SWRESET);
    rt_thread_mdelay(150);

    /* Sleep out */
    cmd_only(ST7735_SLPOUT);
    rt_thread_mdelay(120);

    /* Frame rate control (normal mode) */
    cmd_data(ST7735_FRMCTR1, (uint8_t[]){0x01, 0x2C, 0x2D}, 3);
    cmd_data(ST7735_FRMCTR2, (uint8_t[]){0x01, 0x2C, 0x2D}, 3);
    cmd_data(ST7735_FRMCTR3, (uint8_t[]){0x01, 0x2C, 0x2D,
                                          0x01, 0x2C, 0x2D}, 6);

    /* Display inversion control */
    cmd_data(ST7735_INVCTR, (uint8_t[]){0x07}, 1);

    /* Power control */
    cmd_data(ST7735_PWCTR1, (uint8_t[]){0xA2, 0x02, 0x84}, 3);
    cmd_data(ST7735_PWCTR2, (uint8_t[]){0xC5}, 1);
    cmd_data(ST7735_PWCTR3, (uint8_t[]){0x0A, 0x00}, 2);
    cmd_data(ST7735_PWCTR4, (uint8_t[]){0x8A, 0x2A}, 2);
    cmd_data(ST7735_PWCTR5, (uint8_t[]){0x8A, 0xEE}, 2);

    /* VCOM */
    cmd_data(ST7735_VMCTR1, (uint8_t[]){0x0E}, 1);

    /* Inversion off */
    cmd_only(ST7735_INVOFF);

    /* Memory access: top-to-bottom, left-to-right, BGR order (KMR panel) */
    cmd_data(ST7735_MADCTL, (uint8_t[]){0x08}, 1);

    /* 16-bit colour (RGB565) */
    cmd_data(ST7735_COLMOD, (uint8_t[]){0x05}, 1);

    /* Column address set  (with offset) */
    cmd_data(ST7735_CASET, (uint8_t[]){
        0x00, ST7735_XSTART,
        0x00, ST7735_XSTART + ST7735_WIDTH - 1}, 4);

    /* Row address set  (with offset) */
    cmd_data(ST7735_RASET, (uint8_t[]){
        0x00, ST7735_YSTART,
        0x00, ST7735_YSTART + ST7735_HEIGHT - 1}, 4);

    /* Positive gamma correction */
    cmd_data(ST7735_GMCTRP1, (uint8_t[]){
        0x02, 0x1C, 0x07, 0x12, 0x37, 0x32, 0x29, 0x2D,
        0x29, 0x25, 0x2B, 0x39, 0x00, 0x01, 0x03, 0x10}, 16);

    /* Negative gamma correction */
    cmd_data(ST7735_GMCTRN1, (uint8_t[]){
        0x03, 0x1D, 0x07, 0x06, 0x2E, 0x2C, 0x29, 0x2D,
        0x2E, 0x2E, 0x37, 0x3F, 0x00, 0x00, 0x02, 0x10}, 16);

    /* Normal display mode on */
    cmd_only(ST7735_NORON);
    rt_thread_mdelay(10);

    /* Display on */
    cmd_only(ST7735_DISPON);
    rt_thread_mdelay(100);
}

/* ── Public API ────────────────────────────────────────────────────── */

int st7735_init(void)
{
    rt_kprintf("[ST7735] Initializing...\r\n");

    gpio_init();
    spi_init();

    /* Hardware reset pulse */
    RST_HIGH();
    rt_thread_mdelay(5);
    RST_LOW();
    rt_thread_mdelay(20);
    RST_HIGH();
    rt_thread_mdelay(150);

    st7735_init_sequence();
    st7735_fill_screen(COLOR_BLACK);

    rt_kprintf("[ST7735] OK  128x160\r\n");
    return 0;
}

void st7735_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    x0 += ST7735_XSTART;
    x1 += ST7735_XSTART;
    y0 += ST7735_YSTART;
    y1 += ST7735_YSTART;

    cmd_data(ST7735_CASET, (uint8_t[]){x0 >> 8, x0 & 0xFF,
                                        x1 >> 8, x1 & 0xFF}, 4);
    cmd_data(ST7735_RASET, (uint8_t[]){y0 >> 8, y0 & 0xFF,
                                        y1 >> 8, y1 & 0xFF}, 4);
}

void st7735_draw_pixel(uint16_t x, uint16_t y, uint16_t color)
{
    if (x >= ST7735_WIDTH || y >= ST7735_HEIGHT)
        return;

    st7735_set_window(x, y, x, y);

    CS_LOW();
    cmd(ST7735_RAMWR);
    dat(color >> 8);
    dat(color & 0xFF);
    CS_HIGH();
}

void st7735_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    uint32_t total, i;
    uint8_t hi, lo;

    if (w == 0 || h == 0) return;
    if ((x + w) > ST7735_WIDTH)  w = ST7735_WIDTH  - x;
    if ((y + h) > ST7735_HEIGHT) h = ST7735_HEIGHT - y;

    st7735_set_window(x, y, x + w - 1, y + h - 1);

    hi = color >> 8;
    lo = color & 0xFF;
    total = (uint32_t)w * h;

    CS_LOW();
    cmd(ST7735_RAMWR);
    for (i = 0; i < total; i++)
    {
        dat(hi);
        dat(lo);
    }
    CS_HIGH();
}

void st7735_fill_screen(uint16_t color)
{
    st7735_fill_rect(0, 0, ST7735_WIDTH, ST7735_HEIGHT, color);
}

void st7735_draw_h_line(uint16_t x, uint16_t y, uint16_t length, uint16_t color)
{
    if (length == 0) return;
    st7735_fill_rect(x, y, length, 1, color);
}

void st7735_draw_v_line(uint16_t x, uint16_t y, uint16_t length, uint16_t color)
{
    if (length == 0) return;
    st7735_fill_rect(x, y, 1, length, color);
}

/* Bresenham line */
void st7735_draw_line(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color)
{
    int16_t dx, dy, err, e2, sx, sy;

    dx = (x1 > x0) ? (int16_t)(x1 - x0) : (int16_t)(x0 - x1);
    dy = (y1 > y0) ? (int16_t)(y1 - y0) : (int16_t)(y0 - y1);
    sx = (x0 < x1) ? 1 : -1;
    sy = (y0 < y1) ? 1 : -1;
    err = dx - dy;

    while (1)
    {
        st7735_draw_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

void st7735_display_on(void)  { cmd_only(ST7735_DISPON);  }
void st7735_display_off(void) { cmd_only(ST7735_DISPOFF); }

/* ── 5x7 bitmap font ──────────────────────────────────────────────── */

static const uint8_t font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /*   (space) */
    {0x00,0x00,0x5F,0x00,0x00}, /* ! */
    {0x00,0x07,0x00,0x07,0x00}, /* " */
    {0x14,0x7F,0x14,0x7F,0x14}, /* # */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* $ */
    {0x23,0x13,0x08,0x64,0x62}, /* % */
    {0x36,0x49,0x55,0x22,0x50}, /* & */
    {0x00,0x05,0x03,0x00,0x00}, /* ' */
    {0x00,0x1C,0x22,0x41,0x00}, /* ( */
    {0x00,0x41,0x22,0x1C,0x00}, /* ) */
    {0x08,0x2A,0x1C,0x2A,0x08}, /* * */
    {0x08,0x08,0x3E,0x08,0x08}, /* + */
    {0x00,0x50,0x30,0x00,0x00}, /* , */
    {0x08,0x08,0x08,0x08,0x08}, /* - */
    {0x00,0x60,0x60,0x00,0x00}, /* . */
    {0x20,0x10,0x08,0x04,0x02}, /* / */
    {0x3E,0x51,0x49,0x45,0x3E}, /* 0 */
    {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
    {0x42,0x61,0x51,0x49,0x46}, /* 2 */
    {0x21,0x41,0x45,0x4B,0x31}, /* 3 */
    {0x18,0x14,0x12,0x7F,0x10}, /* 4 */
    {0x27,0x45,0x45,0x45,0x39}, /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30}, /* 6 */
    {0x01,0x71,0x09,0x05,0x03}, /* 7 */
    {0x36,0x49,0x49,0x49,0x36}, /* 8 */
    {0x06,0x49,0x49,0x29,0x1E}, /* 9 */
    {0x00,0x36,0x36,0x00,0x00}, /* : */
    {0x00,0x56,0x36,0x00,0x00}, /* ; */
    {0x00,0x08,0x14,0x22,0x41}, /* < */
    {0x14,0x14,0x14,0x14,0x14}, /* = */
    {0x41,0x22,0x14,0x08,0x00}, /* > */
    {0x02,0x01,0x51,0x09,0x06}, /* ? */
    {0x32,0x49,0x79,0x41,0x3E}, /* @ */
    {0x7E,0x11,0x11,0x11,0x7E}, /* A */
    {0x7F,0x49,0x49,0x49,0x36}, /* B */
    {0x3E,0x41,0x41,0x41,0x22}, /* C */
    {0x7F,0x41,0x41,0x22,0x1C}, /* D */
    {0x7F,0x49,0x49,0x49,0x41}, /* E */
    {0x7F,0x09,0x09,0x01,0x01}, /* F */
    {0x3E,0x41,0x41,0x51,0x32}, /* G */
    {0x7F,0x08,0x08,0x08,0x7F}, /* H */
    {0x00,0x41,0x7F,0x41,0x00}, /* I */
    {0x20,0x40,0x41,0x3F,0x01}, /* J */
    {0x7F,0x08,0x14,0x22,0x41}, /* K */
    {0x7F,0x40,0x40,0x40,0x40}, /* L */
    {0x7F,0x02,0x04,0x02,0x7F}, /* M */
    {0x7F,0x04,0x08,0x10,0x7F}, /* N */
    {0x3E,0x41,0x41,0x41,0x3E}, /* O */
    {0x7F,0x09,0x09,0x09,0x06}, /* P */
    {0x3E,0x41,0x51,0x21,0x5E}, /* Q */
    {0x7F,0x09,0x19,0x29,0x46}, /* R */
    {0x46,0x49,0x49,0x49,0x31}, /* S */
    {0x01,0x01,0x7F,0x01,0x01}, /* T */
    {0x3F,0x40,0x40,0x40,0x3F}, /* U */
    {0x1F,0x20,0x40,0x20,0x1F}, /* V */
    {0x7F,0x20,0x18,0x20,0x7F}, /* W */
    {0x63,0x14,0x08,0x14,0x63}, /* X */
    {0x03,0x04,0x78,0x04,0x03}, /* Y */
    {0x61,0x51,0x49,0x45,0x43}, /* Z */
};

void st7735_draw_char(uint16_t x, uint16_t y, char c, uint16_t color, uint16_t bg)
{
    uint8_t col, row, line;
    int16_t idx;

    if (c < ' ' || c > 'Z') c = ' ';
    idx = c - ' ';

    for (col = 0; col < 5; col++)
    {
        line = font5x7[idx][col];
        for (row = 0; row < 7; row++)
        {
            if (line & (1 << row))
                st7735_draw_pixel(x + col, y + row, color);
            else
                st7735_draw_pixel(x + col, y + row, bg);
        }
    }
    /* 1-pixel gap between chars */
    for (row = 0; row < 7; row++)
        st7735_draw_pixel(x + 5, y + row, bg);
}

void st7735_draw_string(uint16_t x, uint16_t y, const char *str, uint16_t color, uint16_t bg)
{
    while (*str)
    {
        st7735_draw_char(x, y, *str, color, bg);
        x += 6;    /* 5px char + 1px gap */
        str++;
    }
}

/* ── Waveform plotter ──────────────────────────────────────────────── */

void st7735_plot_waveform(const uint16_t *samples, uint16_t num_samples,
                          uint16_t color, uint16_t bg_color)
{
    uint16_t i;
    uint16_t y, prev_y;
    uint16_t max_val = 0;
    uint16_t plot_h = ST7735_HEIGHT - 10;   /* leave 10 px margin */

    if (num_samples == 0) return;

    for (i = 0; i < num_samples; i++)
        if (samples[i] > max_val) max_val = samples[i];
    if (max_val == 0) max_val = 1;

    st7735_fill_screen(bg_color);

    /* centre grid line */
    st7735_draw_h_line(0, plot_h / 2, ST7735_WIDTH, COLOR_GRAY);

    prev_y = 0;
    for (i = 0; i < num_samples && i < ST7735_WIDTH; i++)
    {
        y = plot_h - (uint16_t)(((uint32_t)samples[i] * plot_h) / max_val);
        if (y >= plot_h) y = plot_h - 1;

        if (i > 0)
            st7735_draw_line(i - 1, prev_y, i, y, color);
        else
            st7735_draw_pixel(i, y, color);

        prev_y = y;
    }
}
