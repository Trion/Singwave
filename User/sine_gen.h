#ifndef SINE_GEN_H
#define SINE_GEN_H

/*
 * sine_gen.h — 50 Hz sine wave generator for CH32V307
 *
 * Output: PA4 (DAC1_OUT1), 0 V … 3.3 V, biased at 1.65 V
 * Runs fully in hardware (TIM2 + DAC + DMA2_CH3) — zero CPU load.
 *
 * Wire PA4 to any of the ADEPT ADC3 input pins:
 *   PF6 (ADC3_IN4 / Va)   PF9  (ADC3_IN7 / Ia)
 *   PF7 (ADC3_IN5 / Vb)   PF10 (ADC3_IN8 / Ib)
 *   PF8 (ADC3_IN6 / Vc)   PC3  (ADC3_IN13 / Ic)
 * Connect GND to GND first.
 */

void sine_gen_init(void);

/*
 * Returns pointer to the 160-entry sine LUT and its size.
 * The array is valid for the lifetime of the application.
 * Use this to stream the LUT over UART without copying.
 */
const uint16_t *sine_gen_get_lut(uint16_t *out_size);

#endif /* SINE_GEN_H */
