/********************************** (C) COPYRIGHT *******************************
* File Name          : main.c
* Author             : WCH
* Version            : V1.0.0
* Date               : 2020/04/30
* Description        : Main program body.
*********************************************************************************
* Copyright (c) 2021 Nanjing Qinheng Microelectronics Co., Ltd.
* Attention: This software (modified or not) and binary are used for 
* microcontroller manufactured by Nanjing Qinheng Microelectronics.
*******************************************************************************/
#include "ch32v30x.h"
#include <rtthread.h>
#include <rthw.h>
#include <stdio.h>
#include "drivers/pin.h"
#include "drv_st7735.h"
#include "sine_gen.h"
#include "square_gen.h"
#include "adc_capture.h"

/* Serial SINE: / SQWAVE: output threads
 * Each streams one full cycle every 200 ms:
 *   SINE:2048,2610,...,1486\r\n
 *   SQWAVE:3848,3848,...,248,248\r\n
 * The PyQt5 sine_viewer.py app parses both frame types.
 * Baud rate: 115200 (uart1, shared with RT-Thread console)
 */
static void serial_sine_thread(void *param)
{
    uint16_t n;
    const uint16_t *lut = sine_gen_get_lut(&n);
    while (1)
    {
        uint16_t i;
        printf("SINE:");
        for (i = 0; i < n; i++)
        {
            if (i < (uint16_t)(n - 1))
                printf("%u,", (unsigned int)lut[i]);
            else
                printf("%u\r\n", (unsigned int)lut[i]);
        }
        rt_thread_mdelay(200);   /* 5 bursts/sec — well within 115200 baud capacity */
    }
}

static void serial_square_thread(void *param)
{
    uint16_t n;
    const uint16_t *lut = square_gen_get_lut(&n);
    while (1)
    {
        uint16_t i;
        printf("SQWAVE:");
        for (i = 0; i < n; i++)
        {
            if (i < (uint16_t)(n - 1))
                printf("%u,", (unsigned int)lut[i]);
            else
                printf("%u\r\n", (unsigned int)lut[i]);
        }
        rt_thread_mdelay(200);
    }
}

/* Global typedef */

/* Global define */

/* LED0 is driven by the pin driver interface of rt  */
#define LED0_PIN  18   //PC3

/* Global Variable */

/* Display update interval (ms) */
#define DISPLAY_UPDATE_MS  100

/* Display thread for waveform visualization */
static void display_thread(void *param)
{
    uint16_t num_samples;
    const uint16_t *lut;

    /* Get square wave LUT */
    lut = square_gen_get_lut(&num_samples);

    rt_kprintf("[Display] Started waveform display thread\r\n");

    while (1)
    {
        /* Update display every DISPLAY_UPDATE_MS milliseconds */
        st7735_plot_waveform(lut, num_samples, COLOR_CYAN, COLOR_BLACK);
        rt_thread_mdelay(DISPLAY_UPDATE_MS);
    }
}

/*********************************************************************
 * @fn      LED1_BLINK_INIT
 *
 * @brief   LED1 directly calls the underlying driver
 *
 * @return  none
 */


void LED1_BLINK_INIT(void)
{
    GPIO_InitTypeDef GPIO_InitStructure={0};
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOA, &GPIO_InitStructure);
}

/*********************************************************************
 * @fn      main
 *
 * @brief   main is just one of the threads, in addition to tshell,idle
 * This main is just a flashing LED, the main thread is registered in 
 * rtthread_startup, tshell uses the serial port to receive interrupts, 
 * and the interrupt stack and thread stack are used separately.
 *
 * @return  none
 */


int main(void)
{
    rt_kprintf("\r\n MCU: CH32V307\r\n");
    SystemCoreClockUpdate();
    rt_kprintf(" SysClk: %dHz\r\n", SystemCoreClock);
    rt_kprintf(" ChipID: %08x\r\n", DBGMCU_GetCHIPID());
    rt_kprintf(" www.wch.cn\r\n");

    /* Start 50 Hz sine wave on PA4 (DAC1_OUT1).
     * Runs via TIM2 + DAC + DMA2_CH3 — zero CPU load after this call.
     * Wire PA4 → ADEPT PF6/PF7/PF8/PF9/PF10/PC3,  GND → GND. */
    sine_gen_init();
    rt_kprintf(" Sine generator started: 50 Hz on PA4\r\n");

    /* Start 50 Hz square wave on PB0 (TIM3_CH3 PWM — zero CPU load) */
    square_gen_init();
    rt_kprintf(" Square generator started: 50 Hz on PB0\r\n");

    /* Initialize ST7735 1.8" SPI display (128x160) */
    st7735_init();

    /* Initialize ADC1 on PA0 for JDS6600 waveform capture
     * WARNING: JDS6600 output must be <= 3.3V amplitude! */
    adc_capture_init();
    rt_kprintf(" ADC capture started on PA0 (JDS6600 CH1)\r\n");

    /* ── Oscilloscope main loop ──────────────────────────────── */
    while (1)
    {
        const uint16_t *samples;
        signal_info_t sig;
        char line[22];
        uint16_t i, y, prev_y;

        #define PLOT_H   110   /* waveform area height */
        #define INFO_Y   112   /* text area starts here */

        /* Capture with trigger stabilization */
        samples = adc_capture_triggered();

        /* Measure all signal parameters */
        adc_measure(samples, ADC_DISPLAY_SAMPLES, &sig);

        /* ── Clear screen ── */
        st7735_fill_screen(COLOR_BLACK);

        /* ── Oscilloscope grid (dotted) ── */
        {
            uint16_t gx, gy;
            /* Horizontal grid: 5 lines */
            for (gy = 0; gy < PLOT_H; gy += (PLOT_H / 4))
            {
                for (gx = 0; gx < ST7735_WIDTH; gx += 4)
                    st7735_draw_pixel(gx, gy, COLOR_GRAY);
            }
            /* Bottom border */
            for (gx = 0; gx < ST7735_WIDTH; gx += 4)
                st7735_draw_pixel(gx, PLOT_H - 1, COLOR_GRAY);
            /* Vertical grid: 5 lines */
            for (gx = 0; gx < ST7735_WIDTH; gx += (ST7735_WIDTH / 4))
            {
                for (gy = 0; gy < PLOT_H; gy += 4)
                    st7735_draw_pixel(gx, gy, COLOR_GRAY);
            }
            /* Centre crosshair solid */
            st7735_draw_h_line(ST7735_WIDTH / 2 - 3, PLOT_H / 2, 7, COLOR_GRAY);
            st7735_draw_v_line(ST7735_WIDTH / 2, PLOT_H / 2 - 3, 7, COLOR_GRAY);
        }

        /* ── Draw waveform ── */
        {
            uint16_t vmin = sig.vmin, vmax = sig.vmax;
            uint16_t range = (vmax > vmin) ? (vmax - vmin) : 1;

            prev_y = 0;
            for (i = 0; i < ADC_DISPLAY_SAMPLES; i++)
            {
                y = PLOT_H - 1 - (uint16_t)(((uint32_t)(samples[i] - vmin) * (PLOT_H - 1)) / range);
                if (y >= PLOT_H) y = PLOT_H - 1;

                if (i > 0)
                    st7735_draw_line(i - 1, prev_y, i, y, COLOR_CYAN);
                else
                    st7735_draw_pixel(i, y, COLOR_CYAN);
                prev_y = y;
            }
        }

        /* ── Separator line ── */
        st7735_draw_h_line(0, INFO_Y - 1, ST7735_WIDTH, COLOR_GRAY);

        /* ── Measurements panel (6 values, 3 rows x 2 columns) ── */

        /* Row 1: Wave type + Frequency */
        {
            char wt[4] = {sig.wave_type, ':', ' ', '\0'};
            st7735_draw_string(2, INFO_Y, wt, COLOR_RED, COLOR_BLACK);

            if (sig.freq_hz >= 1000000)
                rt_snprintf(line, sizeof(line), "%u.%02uMHZ",
                    (unsigned)(sig.freq_hz / 1000000),
                    (unsigned)((sig.freq_hz % 1000000) / 10000));
            else if (sig.freq_hz >= 1000)
                rt_snprintf(line, sizeof(line), "%u.%02uKHZ",
                    (unsigned)(sig.freq_hz / 1000),
                    (unsigned)((sig.freq_hz % 1000) / 10));
            else
                rt_snprintf(line, sizeof(line), "%u HZ", (unsigned)sig.freq_hz);
            st7735_draw_string(20, INFO_Y, line, COLOR_YELLOW, COLOR_BLACK);
        }

        /* Row 2: Vpp + Vrms */
        rt_snprintf(line, sizeof(line), "VPP %u.%02uV",
            (unsigned)(sig.vpp_mv / 1000),
            (unsigned)((sig.vpp_mv % 1000) / 10));
        st7735_draw_string(2, INFO_Y + 10, line, COLOR_GREEN, COLOR_BLACK);

        rt_snprintf(line, sizeof(line), "RMS %u.%02uV",
            (unsigned)(sig.vrms_mv / 1000),
            (unsigned)((sig.vrms_mv % 1000) / 10));
        st7735_draw_string(68, INFO_Y + 10, line, COLOR_GREEN, COLOR_BLACK);

        /* Row 3: Duty + Vmax */
        rt_snprintf(line, sizeof(line), "DTY %u%%", (unsigned)sig.duty_pct);
        st7735_draw_string(2, INFO_Y + 20, line, COLOR_MAGENTA, COLOR_BLACK);

        rt_snprintf(line, sizeof(line), "MAX %u.%02uV",
            (unsigned)(sig.vmax_mv / 1000),
            (unsigned)((sig.vmax_mv % 1000) / 10));
        st7735_draw_string(68, INFO_Y + 20, line, COLOR_WHITE, COLOR_BLACK);

        /* Row 4: Vavg + Vmin */
        {
            uint32_t avg_mv = ((uint32_t)sig.vavg * 3300UL) / 4095UL;
            rt_snprintf(line, sizeof(line), "AVG %u.%02uV",
                (unsigned)(avg_mv / 1000),
                (unsigned)((avg_mv % 1000) / 10));
            st7735_draw_string(2, INFO_Y + 30, line, COLOR_WHITE, COLOR_BLACK);
        }

        rt_snprintf(line, sizeof(line), "MIN %u.%02uV",
            (unsigned)(sig.vmin_mv / 1000),
            (unsigned)((sig.vmin_mv % 1000) / 10));
        st7735_draw_string(68, INFO_Y + 30, line, COLOR_WHITE, COLOR_BLACK);

        rt_thread_mdelay(80);
    }
}



/*********************************************************************
 * @fn      led
 *
 * @brief   Test using the driver interface to operate the I/O port
 *
 * @return  none
 */
int led(void)
{
    rt_uint8_t count;

    rt_pin_mode(LED0_PIN, PIN_MODE_OUTPUT);
    printf("led_SP:%08x\r\n",__get_SP());
    for(count = 0 ; count < 10 ;count++)
    {
        rt_pin_write(LED0_PIN, PIN_LOW);
        rt_kprintf("led on, count : %d\r\n", count);
        rt_thread_mdelay(500);

        rt_pin_write(LED0_PIN, PIN_HIGH);
        rt_kprintf("led off\r\n");
        rt_thread_mdelay(500);
    }
    return 0;
}



MSH_CMD_EXPORT(led,  led sample by using I/O drivers);



