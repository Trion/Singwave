/*
 * File      : adc_capture.h
 * ADC oscilloscope capture + signal measurements
 *
 * Connection:
 *   JDS6600 CH1 OUT ──── PA0 (ADC1 channel 0)
 *   JDS6600 GND     ──── GND
 *
 * WARNING: JDS6600 output must be <= 3.3V!
 * NOTE:   Set JDS6600 DC offset = amplitude/2 for full waveform view.
 *         Without offset, negative portion is clipped.
 */

#ifndef ADC_CAPTURE_H
#define ADC_CAPTURE_H

#include <stdint.h>

/* Capture 256 samples, display 128 (allows trigger search) */
#define ADC_RAW_SAMPLES     256
#define ADC_DISPLAY_SAMPLES 128

/* Signal measurements */
typedef struct {
    uint16_t vmin;          /* min ADC (0-4095) */
    uint16_t vmax;          /* max ADC (0-4095) */
    uint16_t vavg;          /* average ADC */
    uint16_t vpp_mv;        /* peak-to-peak mV */
    uint16_t vrms_mv;       /* RMS voltage mV */
    uint16_t vmax_mv;       /* max voltage mV */
    uint16_t vmin_mv;       /* min voltage mV */
    uint32_t freq_hz;       /* frequency Hz */
    uint8_t  duty_pct;      /* duty cycle 0-100% */
    char     wave_type;     /* 'S'=sine, 'Q'=square, 'T'=triangle */
    uint32_t capture_us;    /* actual capture duration in microseconds */
} signal_info_t;

void             adc_capture_init(void);
const uint16_t  *adc_capture_triggered(void);
void             adc_measure(const uint16_t *samples, uint16_t count, signal_info_t *info);

#endif
