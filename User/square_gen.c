/********************************** (C) COPYRIGHT *******************************
 * File Name   : square_gen.c
 * Description : 50 Hz square wave generator — CH32V307 @ 96 MHz HSE
 *
 * Clock tree (from system_ch32v30x.c, SYSCLK_FREQ_96MHz_HSE):
 *   SYSCLK  = 96 MHz
 *   APB1    = SYSCLK / 2  = 48 MHz   (PPRE1_DIV2)
 *   TIM3 clk= APB1  × 2  = 96 MHz   (×2 when APB1 prescaler ≠ 1)
 *
 * TIM3 settings:
 *   PSC  = 47   →  count clock = 96 MHz / 48 = 2 MHz
 *   ARR  = 39 999  →  period = 40 000 counts  →  50 Hz
 *   CCR3 = 20 000  →  50 % duty cycle
 *
 * Hardware path (zero CPU load after init):
 *   TIM3 CH3 PWM → PB0 (AF_PP, 50 MHz)
 *
 * Serial LUT (same amplitude scale as sine_gen for consistent viewer display):
 *   HIGH: 3848 counts ≈ 3.10 V   (DAC_BIAS + DAC_AMPLITUDE = 2048 + 1800)
 *   LOW : 248  counts ≈ 0.20 V   (DAC_BIAS − DAC_AMPLITUDE = 2048 − 1800)
 *******************************************************************************/
#include "ch32v30x.h"
#include "square_gen.h"

/* ── tuneable constants ─────────────────────────────────────────────────── */
#define LUT_SIZE        160          /* samples per cycle (matches sine_gen)  */
#define SQ_HIGH         3848U        /* counts for logic-high half            */
#define SQ_LOW          248U         /* counts for logic-low  half            */

#define TIM3_PSC        47           /* count clock = 96 MHz / 48 = 2 MHz    */
#define TIM3_ARR        39999        /* period = 2 MHz / 40 000 = 50 Hz      */
#define TIM3_CCR3       20000        /* 50 % duty                             */
/* ────────────────────────────────────────────────────────────────────────── */

static uint16_t s_lut[LUT_SIZE];    /* square-wave look-up table (for serial) */

/* Build the square LUT once at start-up */
static void build_lut(void)
{
    uint16_t i;
    for (i = 0; i < LUT_SIZE; i++)
        s_lut[i] = (i < (LUT_SIZE / 2)) ? SQ_HIGH : SQ_LOW;
}

/* PB0 → TIM3_CH3 alternate function push-pull */
static void pb0_af_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    gpio.GPIO_Pin   = GPIO_Pin_0;
    gpio.GPIO_Mode  = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &gpio);
}

/* TIM3 CH3 PWM — 50 Hz, 50 % duty cycle */
static void tim3_pwm_init(void)
{
    TIM_TimeBaseInitTypeDef tb  = {0};
    TIM_OCInitTypeDef       oc  = {0};

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);

    tb.TIM_Prescaler     = TIM3_PSC;
    tb.TIM_CounterMode   = TIM_CounterMode_Up;
    tb.TIM_Period        = TIM3_ARR;
    tb.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM3, &tb);

    oc.TIM_OCMode      = TIM_OCMode_PWM1;      /* high while CNT < CCR       */
    oc.TIM_OutputState = TIM_OutputState_Enable;
    oc.TIM_Pulse       = TIM3_CCR3;
    oc.TIM_OCPolarity  = TIM_OCPolarity_High;
    TIM_OC3Init(TIM3, &oc);

    TIM_OC3PreloadConfig(TIM3, TIM_OCPreload_Enable);
    TIM_ARRPreloadConfig(TIM3, ENABLE);

    TIM_Cmd(TIM3, ENABLE);
}

/*
 * square_gen_init — call once (main thread or any RT-Thread thread).
 * After return TIM3 drives PB0 as 50 Hz / 50 % PWM with no CPU involvement.
 */
void square_gen_init(void)
{
    build_lut();
    pb0_af_init();
    tim3_pwm_init();
}

/*
 * square_gen_get_lut — returns a read-only pointer to the square-wave LUT.
 * out_size receives the number of entries (LUT_SIZE = 160).
 */
const uint16_t *square_gen_get_lut(uint16_t *out_size)
{
    if (out_size) *out_size = (uint16_t)LUT_SIZE;
    return s_lut;
}
