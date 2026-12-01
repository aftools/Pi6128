/*
 * This file is part of the Pi464 project.
 *
 * Copyright (C) 2026 Ivan Vettori
 *
 * This file is the author's original work and is released
 * under the GNU General Public License v3.0.
 * You may redistribute and/or modify it under the terms of the GPLv3.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty
 * of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GPLv3 license for more details.
 *
 * AY3891.h  –  AY-3-8910 (PSG) emulator for MSX on RP2040
 *
 * MODIFICATIONS for use on Amstrad CPC464 (relative to the original PiMSX):
 *   - AY_CLOCK_HZ: 1000000 (actual CPC PSG clock) instead of
 *     1789772 (clock PSG MSX NTSC)
 *   - Register 14: on the CPC the PSG does not drive a joystick as on MSX, but
 *     is the channel through which the PPI 8255 reads the keyboard matrix
 *     (10x8): row SELECTION occurs through PPI Port C
 *     (cpcKeyboardRowSel, written in ppi8255.h), while data READING
 *     occurs here in readData() when selected register = 14, returning
 *     keyMatrix[cpcKeyboardRowSel] (see keyboard_matrix.h and the points
 *     marked "CPC MODIFICATION" in AY3891.cpp). Register 14 remains
 *     writable in writeData() for compatibility with the generic AY3891
 *     interface, but writing has no effect on row selection.
 *   - Everything else (tone/noise/envelope synthesis, mixer, ring
 *     buffer, PWM IRQ) is unchanged from the original.
															
 * ============================================================
 * Output : GPIO15 → PWM 8-bit → filtro RC → PAM8403
 *
 * Architecture:
 *   • Core0 calls update() in the throttle loop to fill the ring buffer
 *   • PWM ISR (Core0) reads one sample per PWM cycle → duty cycle
 *
 * Design choices:
 *   • Sample rate  22050 Hz
 *   • PWM resolution  8-bit (256 levels)
 *   • Integer Q10 accumulators – no floating point
 *   • Hardware-accurate logarithmic LUT (16 levels, measured on the real chip)
 *   • 1024-sample ring buffer (~46 ms): ample margin against throttle underruns
 *
 * Anti-glitch strategy (periodic ticks):
 *   The classic problem is that delayMicroseconds() blocks Core0 while the ISR
 *   consumes the buffer. With a frame budget of ~8 ms and another ~8 ms delay,
 *   the 512-sample buffer (23 ms) empties before the next update().
 *
 *   Solution: update() becomes DEMAND-DRIVEN.
 *   Instead of always producing a fixed number of samples, it produces enough
 *   samples to bring the buffer to AY_BUF_HIGH_WATER.
 *   The throttle loop in MSXloop calls psg.update() instead of
 *   delayMicroseconds(), yielding CPU without ever leaving the buffer empty.
 *
 * Precomputed Q10 constants (×1024 the actual value):
 *   TONE_STEP  = AY_CLK × 128  / SAMPLE_RATE  = 10 389
 *   NOISE_STEP = AY_CLK × 64   / SAMPLE_RATE  =  5 194
 *   ENV_STEP   = AY_CLK × 4    / SAMPLE_RATE  =    324
 *
 * AY-3-8910 register map:
 *   R0-R5   Tone period A/B/C (12-bit, split into low+high)
 *   R6      Noise period (5-bit)
 *   R7      Mixer: bits 0-2 = tone A/B/C disable, bits 3-5 = noise A/B/C disable
 *   R8-R10  Volume A/B/C (4-bit) | bit4=envelope mode
 *   R11-R12 Envelope period (16-bit)
 *   R13     Envelope shape (4-bit): CONT ATT ALT HOLD
 *   R14     Port A I/O (joystick 1, input) -- on CPC: see note above, reused for keyboard
 *   R15     Port B I/O (joystick 2, input)
 *
 */

#pragma once
#include <Arduino.h>
#include "hardware/pwm.h"
#include "hardware/irq.h"
#include "hardware/clocks.h"

// ─── Hardware configuration ───────────────────────────────────────────────────
#define AY_AUDIO_PIN      15          // GPIO15 = slice 7, channel B
#define AY_SAMPLE_RATE    22050       // Hz
#define AY_CLOCK_HZ       1000000UL  // CPC MODIFICATION: actual CPC PSG clock

// ─── Master volume ───────────────────────────────────────────────────────────
// Range 0-255: 255 = maximum hardware level, 0 = absolute silence.
// Incorporated into _scaledVolLUT once in begin(); zero runtime overhead.
#define AY_MASTER_VOLUME  20         // ← set the volume here (0-255)

// ─── Ring buffer (power of 2) ─────────────────────────────────────────────────
// 1024 samples = ~46 ms: absorbs throttle delay (~8 ms) +
// timing variations without underrun.
#define AY_BUF_BITS       10
#define AY_BUF_SIZE       (1 << AY_BUF_BITS)   // 1024 campioni (~46 ms)
#define AY_BUF_MASK       (AY_BUF_SIZE - 1)

// ─── Buffer watermark (update demand-driven) ─────────────────────────────────
// update() produces samples until HIGH_WATER is reached, then stops.
// Called in the throttle loop (see MSXloop) instead of delayMicroseconds():
// keeps the buffer full without blocking the ISR.
//   HIGH_WATER 800 = ~36 ms  (< BUF_SIZE − 32: lascia margine di sicurezza)
//   LOW_WATER  368 = ~1 frame (diagnostic threshold: reaching this indicates a problem)
#define AY_BUF_HIGH_WATER 950
#define AY_BUF_LOW_WATER  368

// ─── Costanti Q10 (integer × 1024) ───────────────────────────────────────────
#define AY_TONE_STEP_Q10   ((uint32_t)(AY_CLOCK_HZ * 128UL / AY_SAMPLE_RATE))
#define AY_NOISE_STEP_Q10  ((uint32_t)(AY_CLOCK_HZ * 64UL  / AY_SAMPLE_RATE))
#define AY_ENV_STEP_Q10    ((uint32_t)(AY_CLOCK_HZ * 4UL   / AY_SAMPLE_RATE))

// ─────────────────────────────────────────────────────────────────────────────
class AY3891 {
public:
    AY3891();

    // Init / reset
    void    begin();
    void    reset();

    // Z80 interface (ports 0xA0 / 0xA1 / 0xA2)
    void    selectRegister(uint8_t reg);   // OUT 0xA0
    void    writeData(uint8_t value);       // OUT 0xA1
    uint8_t readData() const;               // IN  0xA2

    uint8_t getSelectedRegister() const { return _selReg; }

    // Joystick state for ports A and B
    void    setPortA(uint8_t state)  { _portA = state; }
    uint8_t getPortA()         const { return _portA;  }
    void    setPortB(uint8_t state)  { _portB = state; }
    uint8_t getPortB()         const { return _portB;  }

    // Samples available in the buffer (ISR-safe read via atomic snapshot)
    uint16_t available() const {
        return (uint16_t)((_wIdx - _rIdx) & AY_BUF_MASK);
    }

    // Produce samples until the buffer reaches AY_BUF_HIGH_WATER.
    // Call once per frame (after pushFrameToDisplay) and in the throttle
    // loop, replacing delayMicroseconds().
    // If the buffer is already above HIGH_WATER, return immediately (no-op).
    void    update();

private:
    uint8_t _regs[16];
    uint8_t _selReg;
    uint8_t _portA;
    uint8_t _portB;

    // ── Canali tono ──────────────────────────────────────────────────────────
    struct ToneCh {
        uint32_t accum;
        uint8_t  out;
    };
    ToneCh _chA, _chB, _chC;

    // ── Rumore ───────────────────────────────────────────────────────────────
    uint32_t _noiseAccum;
    uint32_t _noiseLFSR;
    uint8_t  _noiseOut;

    // ── Envelope (counter + attack XOR model, as in openMSX/MAME) ─────
    uint32_t _envAccum;
    uint8_t  _envCounter;
    uint8_t  _envAttack;
    bool     _envHolding;
    uint8_t  _envVol;
    uint8_t  _envLevel;

    // ── Precomputed channel levels ───────────────────────────────────────────
    uint8_t  _levelA;
    uint8_t  _levelB;
    uint8_t  _levelC;

    // ── Ring buffer ──────────────────────────────────────────────────────────
    volatile uint8_t  _buf[AY_BUF_SIZE];
    volatile uint16_t _wIdx;
    volatile uint16_t _rIdx;

    uint _pwmSlice;

    static const uint8_t _volLUT[16];
    uint8_t _scaledVolLUT[16];

    static AY3891* _instance;
    static void    _pwmISR();

    void    _stepTone(ToneCh& ch, uint16_t period);
    void    _stepNoise(uint8_t noisePeriod);
    void    _stepEnvelope();
    void    _initEnvelope();
    uint8_t _mixSample();
    void    _pushSample(uint8_t s);
};
