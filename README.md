# Singwave

A portable digital oscilloscope built on the **CH32V307** RISC-V microcontroller with **RT-Thread RTOS**, featuring real-time waveform capture, signal analysis, and a 1.8" TFT display.

![MCU](https://img.shields.io/badge/MCU-CH32V307-blue)
![RTOS](https://img.shields.io/badge/RTOS-RT--Thread-green)
![Display](https://img.shields.io/badge/Display-ST7735R%20128x160-orange)
![License](https://img.shields.io/badge/License-MIT-yellow)

## Demo

| Oscilloscope Display | Hardware Setup |
|:---:|:---:|
| ![Square wave capture](doc/1.jpg) | ![CH32V307 with KMR 1.8" display](doc/2.jpg) |

*Square wave capture from JDS6600 at 5.98 kHz — showing waveform, frequency, Vpp, Vrms, duty cycle, and voltage measurements on the KMR 1.8" ST7735R display connected to the CH32V307 board.*

## Features

### Oscilloscope Mode
- **Real-time ADC capture** on PA0 (12-bit, 4096 levels)
- **Trigger stabilization** — rising-edge detection across 256-sample buffer
- **Hardware-timed sampling** using TIM4 (1 MHz counter) for accurate frequency measurement
- **Auto-scaling waveform** display with oscilloscope-style dotted grid

### Signal Measurements
| Parameter | Description |
|-----------|-------------|
| Frequency | Hz / kHz / MHz with hardware timing |
| Vpp | Peak-to-peak voltage |
| Vrms | RMS voltage (integer math) |
| Vmax / Vmin | Maximum and minimum voltage |
| Vavg | Average voltage |
| Duty Cycle | Percentage (0–100%) |
| Wave Type | Auto-detect: **S**ine, **Q**uare, **T**riangle |

### Signal Generators (built-in)
- **Sine wave** — 50 Hz on PA4 via DAC + DMA (zero CPU load)
- **Square wave** — 50 Hz on PB0 via TIM3 PWM (zero CPU load)

### Display
- **KMR 1.8" SPI TFT** (128x160, ST7735R controller, RGB565)
- Waveform plot with dotted graticule grid
- 4-row measurement panel with color-coded values
- ~12 FPS refresh rate

## Hardware

### Bill of Materials

| Component | Specification |
|-----------|---------------|
| MCU Board | CH32V307 (RISC-V, 96 MHz, 256KB Flash, 64KB RAM) |
| Display | KMR 1.8" SPI TFT 128x160 (ST7735R) |
| Signal Source | JDS6600 DDS Generator (or any 0–3.3V signal) |

### Pin Connections

#### Display (SPI1)

| KMR Pin | MCU Pin | Function |
|---------|---------|----------|
| SCL | PA5 | SPI1_SCK (display clock) |
| SDA | PA7 | SPI1_MOSI (display data) |
| CS | PC0 | Chip Select (GPIO) |
| AO | PC1 | Data/Command (GPIO) |
| RESET | PC2 | Hardware Reset (GPIO) |
| VCC | 3.3V | Power |
| GND | GND | Ground |
| LED+ | 3.3V | Backlight |
| LED- | GND | Backlight ground |

> **Note:** The MOSI/MISO/SCK pins on the KMR module are for the **SD card only**. The display uses SCL and SDA.

#### ADC Input

| Signal | MCU Pin | Function |
|--------|---------|----------|
| Signal In | PA0 | ADC1 Channel 0 |
| GND | GND | Common ground |

> **Warning:** Input voltage must not exceed **3.3V**. For bipolar signal generators like the JDS6600, set DC offset to half the amplitude (e.g., offset = 1.650V for 3.3Vpp).

#### Signal Generator Outputs

| Signal | MCU Pin | Function |
|--------|---------|----------|
| Sine Out | PA4 | DAC1_OUT1 (50 Hz) |
| Square Out | PB0 | TIM3_CH3 PWM (50 Hz) |

## Project Structure

```
Singwave/
├── User/
│   ├── main.c              # Oscilloscope main loop
│   ├── adc_capture.c/h     # ADC + TIM4 timing + signal measurements
│   ├── sine_gen.c/h        # DAC sine wave generator
│   └── square_gen.c/h      # PWM square wave generator
├── drivers/
│   ├── drv_st7735.c/h      # ST7735R SPI display driver (5x7 font)
│   ├── drv_gpio.c/h        # GPIO pin driver
│   └── drv_usart.c/h       # UART driver
├── Peripheral/             # CH32V307 HAL (WCH official)
├── rtthread/               # RT-Thread RTOS kernel + finsh shell
├── Core/                   # RISC-V core support
├── Startup/                # Startup assembly
├── Ld/Link.ld              # Linker script
└── tools/
    └── sine_viewer.py      # PyQt5 serial waveform viewer
```

## Building

### Requirements
- [MounRiver Studio 2](http://www.mounriver.com/) (includes RISC-V GCC toolchain)

### Build
Open the project in MounRiver Studio and build, or from the command line:

```bash
export PATH="/c/MounRiver/MounRiver_Studio2/resources/app/resources/win32/components/WCH/Toolchain/RISC-V Embedded GCC/bin:$PATH"
export PATH="/c/MounRiver/MounRiver_Studio2/resources/app/resources/win32/others/Build_Tools/Make/bin:$PATH"

cd obj
make -j8
```

### Flash
Use WCH-Link programmer via MounRiver Studio or `wch-isp` tool.

## Usage

1. **Connect the display** following the pin table above
2. **Connect a signal** to PA0 (0–3.3V range)
3. **Power on** — the oscilloscope starts automatically
4. The display shows:
   - Waveform with auto-scaling and trigger stabilization
   - Dotted oscilloscope grid with center crosshair
   - Signal measurements: wave type, frequency, Vpp, Vrms, duty cycle, Vmax, Vmin, Vavg

### JDS6600 Setup
For proper waveform display with the JDS6600 DDS generator:
- Set amplitude to **3.300V** (do not exceed 3.3V)
- Set DC offset to **1.650V** (shifts bipolar output into ADC range)
- Supported waveforms: Sine, Square, Triangle

### Serial Monitor
The MCU also streams waveform data over UART1 at 115200 baud:
```
SINE:2048,2610,...,1486
SQWAVE:3848,3848,...,248,248
```
Use `tools/sine_viewer.py` (PyQt5) to visualize on PC.

## Architecture

```
┌─────────────────────────────────────────────┐
│              RT-Thread RTOS                  │
├──────────┬──────────┬───────────────────────┤
│  main()  │  serial  │  finsh shell (UART1)  │
│  thread  │  threads │                       │
├──────────┴──────────┴───────────────────────┤
│  ADC Capture    │  Signal Generators        │
│  (ADC1 + TIM4)  │  (DAC + TIM2/TIM3 + DMA) │
├─────────────────┼───────────────────────────┤
│  ST7735 Driver  │  CH32V307 HAL             │
│  (SPI1 + GPIO)  │  (Peripheral Library)     │
└─────────────────┴───────────────────────────┘
```

## License

MIT
