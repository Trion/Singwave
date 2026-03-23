/********************************** (C) COPYRIGHT *******************************
 * File Name   : sine_gen.c
 * Description : 50 Hz sine wave generator — CH32V307 @ 96 MHz HSE
 *
 * Clock tree (from system_ch32v30x.c, SYSCLK_FREQ_96MHz_HSE):
 *   SYSCLK  = 96 MHz
 *   APB1    = SYSCLK / 2  = 48 MHz   (PPRE1_DIV2)
 *   TIM2 clk= APB1  × 2  = 96 MHz   (×2 when APB1 prescaler ≠ 1)
 *
 * Target DAC update rate = 8 000 Hz  (matches ADEPT ADC3 trigger via TIM2_CC2)
 *   TIM2 ARR = 96 000 000 / 8 000 - 1 = 11 999
 *
 * LUT: 160 samples per period → output frequency = 8 000 / 160 = 50 Hz
 * Bias  : 2048 counts = 1.65 V  (VDDA/2)
 * Ampl  : ±1 800 counts = ±1.45 V peak → swing 248 … 3 848 (0.20 V … 3.10 V)
 *         safely inside 0–3.3 V at all times.
 *
 * Hardware path (zero CPU load after init):
 *   TIM2 Update → DAC_Trigger_T2_TRGO → DAC CH1 → DMA2_Channel3 (circular)
 *                                                → PA4 (DAC1_OUT1)
 *******************************************************************************/
#include "ch32v30x.h"
#include "sine_gen.h"
#include <math.h>

/* ── tuneable constants ─────────────────────────────────────────────────── */
#define LUT_SIZE        160          /* samples per sine cycle               */
#define DAC_BIAS        2048         /* mid-scale (1.65 V)                   */
#define DAC_AMPLITUDE   1800         /* peak counts (≈1.45 V)               */
#define TIM2_ARR        11999        /* 96 MHz / 8 kHz - 1                  */
/* ────────────────────────────────────────────────────────────────────────── */

static uint16_t s_lut[LUT_SIZE];    /* sine look-up table (12-bit, right-aligned) */

/* Build the sine LUT once at start-up */
static void build_lut(void)
{
    for (int i = 0; i < LUT_SIZE; i++) {
        double angle = 2.0 * M_PI * (double)i / (double)LUT_SIZE;
        int32_t val  = DAC_BIAS + (int32_t)((double)DAC_AMPLITUDE * sin(angle));
        if (val < 0)    val = 0;
        if (val > 4095) val = 4095;
        s_lut[i] = (uint16_t)val;
    }
}

/* TIM2 — generates the 8 kHz Update event that triggers the DAC */
static void tim2_init(void)
{
    TIM_TimeBaseInitTypeDef init = {0};

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

    init.TIM_Prescaler     = 0;
    init.TIM_CounterMode   = TIM_CounterMode_Up;
    init.TIM_Period        = TIM2_ARR;
    init.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM2, &init);

    /* TRGO = Update event → feeds DAC_Trigger_T2_TRGO */
    TIM_SelectOutputTrigger(TIM2, TIM_TRGOSource_Update);

    TIM_Cmd(TIM2, ENABLE);
}

/* PA4 → DAC1_OUT1 (analog input mode, no pull-up/down) */
static void pa4_analog_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    gpio.GPIO_Pin  = GPIO_Pin_4;
    gpio.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOA, &gpio);
}

/* DMA2_Channel3 — circularly feeds s_lut[] into DAC R12BDHR1 */
static void dma_init(void)
{
    DMA_InitTypeDef dma = {0};

    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA2, ENABLE);

    DMA_DeInit(DMA2_Channel3);
    dma.DMA_PeripheralBaseAddr = (uint32_t)&DAC->R12BDHR1;   /* DAC CH1 12-bit right-aligned */
    dma.DMA_MemoryBaseAddr     = (uint32_t)s_lut;
    dma.DMA_DIR                = DMA_DIR_PeripheralDST;
    dma.DMA_BufferSize         = LUT_SIZE;
    dma.DMA_PeripheralInc      = DMA_PeripheralInc_Disable;
    dma.DMA_MemoryInc          = DMA_MemoryInc_Enable;
    dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord;  /* 16-bit */
    dma.DMA_MemoryDataSize     = DMA_MemoryDataSize_HalfWord;
    dma.DMA_Mode               = DMA_Mode_Circular;                /* loop forever */
    dma.DMA_Priority           = DMA_Priority_High;
    dma.DMA_M2M                = DMA_M2M_Disable;
    DMA_Init(DMA2_Channel3, &dma);

    DMA_Cmd(DMA2_Channel3, ENABLE);
}

/* DAC channel 1 — triggered by TIM2 TRGO, DMA enabled */
static void dac_init(void)
{
    DAC_InitTypeDef dac = {0};

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_DAC, ENABLE);

    dac.DAC_Trigger        = DAC_Trigger_T2_TRGO;
    dac.DAC_WaveGeneration = DAC_WaveGeneration_None;
    dac.DAC_OutputBuffer   = DAC_OutputBuffer_Enable;
    DAC_Init(DAC_Channel_1, &dac);

    DAC_DMACmd(DAC_Channel_1, ENABLE);
    DAC_Cmd(DAC_Channel_1, ENABLE);
}

/*
 * sine_gen_init — call once (from main thread or any RT-Thread thread).
 * After return the DAC/DMA/TIM2 run autonomously; no further CPU involvement.
 */
void sine_gen_init(void)
{
    build_lut();
    pa4_analog_init();
    dma_init();
    dac_init();
    tim2_init();      /* start TIM2 last so DMA+DAC are ready before first trigger */
}

/*
 * sine_gen_get_lut — returns a read-only pointer to the sine LUT.
 * out_size receives the number of entries (LUT_SIZE = 160).
 */
const uint16_t *sine_gen_get_lut(uint16_t *out_size)
{
    if (out_size) *out_size = (uint16_t)LUT_SIZE;
    return s_lut;
}
