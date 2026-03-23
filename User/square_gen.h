#ifndef SQUARE_GEN_H
#define SQUARE_GEN_H

/*
 * square_gen.h — 50 Hz square wave generator for CH32V307
 *
 * Output: PB0 (TIM3_CH3), 0 V / 3.3 V, 50% duty cycle, 50 Hz
 * Runs fully in hardware (TIM3 PWM) — zero CPU load after init.
 *
 * Clock derivation (SYSCLK_FREQ_96MHz_HSE):
 *   APB1 = 48 MHz  →  TIM3 clock = 96 MHz  (×2 because APB1 prescaler ≠ 1)
 *   PSC  = 47  →  count clock = 2 MHz
 *   ARR  = 39 999  →  frequency = 2 MHz / 40 000 = 50 Hz
 *   CCR3 = 20 000  →  50 % duty cycle
 *
 * Wire PB0 to any of the ADEPT ADC3 input pins:
 *   PF6 (ADC3_IN4 / Va)   PF9  (ADC3_IN7 / Ia)
 *   PF7 (ADC3_IN5 / Vb)   PF10 (ADC3_IN8 / Ib)
 *   PF8 (ADC3_IN6 / Vc)   PC3  (ADC3_IN13 / Ic)
 * Connect GND to GND first.
 */

#include <stdint.h>

void square_gen_init(void);

/*
 * Returns a pointer to the 160-entry square-wave LUT and its size.
 * Values are 12-bit DAC counts matching the sine generator scale:
 *   HIGH half: 3848 counts (~3.1 V)   LOW half: 248 counts (~0.2 V)
 * Used only for serial streaming — the hardware output is TIM3 PWM.
 */
const uint16_t *square_gen_get_lut(uint16_t *out_size);

#endif /* SQUARE_GEN_H */
