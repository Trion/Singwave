/*
 * File      : adc_capture.c
 * ADC oscilloscope capture with hardware-timed sampling
 *
 * Uses TIM4 as a free-running microsecond counter to measure
 * exact capture duration — gives accurate frequency regardless
 * of ADC clock setting or software overhead.
 */

#include "ch32v30x.h"
#include "adc_capture.h"

static uint16_t raw_buf[ADC_RAW_SAMPLES];
static uint32_t last_capture_us = 0;   /* measured capture duration */

/* ── TIM4 microsecond counter ──────────────────────────────────────── */

static void timer_init(void)
{
    TIM_TimeBaseInitTypeDef t = {0};

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);

    /*
     * TIM4 clock = APB1 x2 = 96 MHz  (APB1 prescaler != 1)
     * Prescaler  = 96-1  → counter clock = 1 MHz (1 us per tick)
     * Period     = 0xFFFF → free-running 16-bit, wraps every ~65 ms
     */
    t.TIM_Prescaler         = 95;
    t.TIM_CounterMode       = TIM_CounterMode_Up;
    t.TIM_Period            = 0xFFFF;
    t.TIM_ClockDivision     = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM4, &t);
    TIM_Cmd(TIM4, ENABLE);
}

static uint16_t timer_read_us(void)
{
    return TIM4->CNT;
}

/* ── ADC init ──────────────────────────────────────────────────────── */

void adc_capture_init(void)
{
    GPIO_InitTypeDef  g = {0};
    ADC_InitTypeDef   a = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1 | RCC_APB2Periph_GPIOA, ENABLE);
    RCC_ADCCLKConfig(RCC_PCLK2_Div8);  /* 96/8 = 12 MHz (within spec) */

    g.GPIO_Pin  = GPIO_Pin_0;
    g.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOA, &g);

    a.ADC_Mode               = ADC_Mode_Independent;
    a.ADC_ScanConvMode       = DISABLE;
    a.ADC_ContinuousConvMode = DISABLE;
    a.ADC_ExternalTrigConv   = ADC_ExternalTrigConv_None;
    a.ADC_DataAlign           = ADC_DataAlign_Right;
    a.ADC_NbrOfChannel       = 1;
    a.ADC_OutputBuffer       = ADC_OutputBuffer_Disable;
    a.ADC_Pga                = ADC_Pga_1;
    ADC_Init(ADC1, &a);

    ADC_RegularChannelConfig(ADC1, ADC_Channel_0, 1, ADC_SampleTime_28Cycles5);
    ADC_Cmd(ADC1, ENABLE);

    ADC_ResetCalibration(ADC1);
    while (ADC_GetResetCalibrationStatus(ADC1));
    ADC_StartCalibration(ADC1);
    while (ADC_GetCalibrationStatus(ADC1));

    /* Start microsecond timer */
    timer_init();
}

static uint16_t adc_read_once(void)
{
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);
    while (!ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC));
    return ADC_GetConversionValue(ADC1);
}

/* Capture 256 samples with hardware timing, return triggered 128-sample window */
const uint16_t *adc_capture_triggered(void)
{
    uint16_t i;
    uint16_t t_start, t_end;
    uint16_t vmin = 4095, vmax = 0, mid;
    uint16_t trig_idx = 0;

    /* Capture raw with timing measurement */
    t_start = timer_read_us();
    for (i = 0; i < ADC_RAW_SAMPLES; i++)
        raw_buf[i] = adc_read_once();
    t_end = timer_read_us();

    /* Calculate elapsed microseconds (handles 16-bit wrap) */
    last_capture_us = (uint16_t)(t_end - t_start);
    if (last_capture_us == 0) last_capture_us = 1;

    /* Find min/max for trigger level */
    for (i = 0; i < ADC_RAW_SAMPLES; i++)
    {
        if (raw_buf[i] < vmin) vmin = raw_buf[i];
        if (raw_buf[i] > vmax) vmax = raw_buf[i];
    }
    mid = (vmin + vmax) / 2;

    /* Find rising edge trigger */
    for (i = 1; i < ADC_RAW_SAMPLES - ADC_DISPLAY_SAMPLES; i++)
    {
        if (raw_buf[i - 1] <= mid && raw_buf[i] > mid)
        {
            trig_idx = i;
            break;
        }
    }

    return &raw_buf[trig_idx];
}

/* Integer square root */
static uint32_t isqrt(uint32_t n)
{
    uint32_t x = n, y = (x + 1) / 2;
    while (y < x) { x = y; y = (x + n / x) / 2; }
    return x;
}

void adc_measure(const uint16_t *samples, uint16_t count, signal_info_t *info)
{
    uint16_t i;
    uint32_t sum = 0;
    uint64_t sq_sum = 0;
    uint16_t vmin = 4095, vmax = 0, mid;
    uint16_t crossings = 0, above = 0;
    int prev_above;
    uint16_t first_rise = 0, last_rise = 0;
    uint8_t found_first = 0;
    uint16_t slope_changes = 0;
    int16_t prev_dir = 0;

    info->capture_us = last_capture_us;

    /* Real sample period from measured capture time */
    /* sample_period_us = capture_us / ADC_RAW_SAMPLES */

    /* Pass 1: min, max, sum, sum-of-squares */
    for (i = 0; i < count; i++)
    {
        uint16_t v = samples[i];
        if (v < vmin) vmin = v;
        if (v > vmax) vmax = v;
        sum += v;
        sq_sum += (uint32_t)v * v;
    }

    info->vmin = vmin;
    info->vmax = vmax;
    info->vavg = (uint16_t)(sum / count);
    info->vpp_mv  = (uint16_t)(((uint32_t)(vmax - vmin) * 3300UL) / 4095UL);
    info->vmax_mv = (uint16_t)(((uint32_t)vmax * 3300UL) / 4095UL);
    info->vmin_mv = (uint16_t)(((uint32_t)vmin * 3300UL) / 4095UL);

    /* Vrms */
    {
        uint32_t mean_sq = (uint32_t)(sq_sum / count);
        uint32_t rms_adc = isqrt(mean_sq);
        info->vrms_mv = (uint16_t)((rms_adc * 3300UL) / 4095UL);
    }

    mid = (vmin + vmax) / 2;

    /* Pass 2: rising edges, duty */
    prev_above = (samples[0] > mid) ? 1 : 0;
    for (i = 1; i < count; i++)
    {
        int cur_above = (samples[i] > mid) ? 1 : 0;
        if (cur_above && !prev_above)
        {
            crossings++;
            if (!found_first) { first_rise = i; found_first = 1; }
            last_rise = i;
        }
        if (cur_above) above++;
        prev_above = cur_above;
    }

    info->duty_pct = (uint8_t)(((uint32_t)above * 100UL) / count);

    /* Frequency using REAL measured timing */
    if (crossings >= 2 && last_capture_us > 0)
    {
        /*
         * span_samples = last_rise - first_rise
         * span_us      = span_samples * (capture_us / RAW_SAMPLES)
         * periods      = crossings - 1
         * period_us    = span_us / periods
         * freq_hz      = 1000000 / period_us
         *
         * Combined: freq = periods * RAW_SAMPLES * 1000000 / (span * capture_us)
         */
        uint16_t span = last_rise - first_rise;
        uint32_t periods = crossings - 1;
        if (span > 0)
        {
            uint64_t num = (uint64_t)periods * ADC_RAW_SAMPLES * 1000000ULL;
            uint64_t den = (uint64_t)span * last_capture_us;
            info->freq_hz = (uint32_t)(num / den);
        }
        else
            info->freq_hz = 0;
    }
    else if (crossings == 1 && last_capture_us > 0)
    {
        info->freq_hz = 1000000UL / last_capture_us;
    }
    else
    {
        info->freq_hz = 0;
    }

    /* Waveform type detection */
    for (i = 2; i < count; i++)
    {
        int16_t d = (int16_t)samples[i] - (int16_t)samples[i - 2];
        int16_t dir = (d > 10) ? 1 : (d < -10) ? -1 : 0;
        if (dir != 0 && dir != prev_dir)
        {
            slope_changes++;
            prev_dir = dir;
        }
    }

    if (vmax - vmin < 50)
        info->wave_type = '-';
    else if (crossings == 0)
        info->wave_type = '?';
    else
    {
        uint16_t ratio = slope_changes / crossings;
        if (ratio <= 3)
            info->wave_type = 'Q';
        else if (ratio <= 6)
            info->wave_type = 'T';
        else
            info->wave_type = 'S';
    }
}
