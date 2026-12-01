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
 */
#pragma once
#include <Arduino.h>
#include "pico/time.h"

// ============================================================
//  Real-time synchronization (throttling)
//
//  The CPC Z80 runs at 4 MHz: 1 T-state = 0.25 us; one scanline
//  CRTC (256 T-states, see crtcTickScanline()) therefore lasts 64us
//  in real time. Without throttling, loop() runs at the maximum speed
//  allowed by the Pico: overclocking (or simply changing how "light"
//  the Z80 step is) makes the virtual CPU run faster than the real CPC,
//  breaking any timing-sensitive routine.
//
//  Uso:
//    - timingInit() ONCE, immediately after firmwareReady = true
//      (warm-up must run at full speed or firmware boot would take real seconds)
//    - timingThrottleScanline() for every consumed scanline, that is,
//      inside the loop's while(tstateAccum >= 256), immediately after
//      crtcTickScanline()
// ============================================================

#define US_PER_SCANLINE   64      // 256 T-state / 4 MHz
#define MAX_CATCHUP_US    20000   // non rincorrere oltre ~1 frame di ritardo

static uint64_t nextScanlineDeadlineUs = 0;

inline void timingInit() {
    nextScanlineDeadlineUs = time_us_64();
}

inline void timingThrottleScanline() {
    nextScanlineDeadlineUs += US_PER_SCANLINE;

    uint64_t now = time_us_64();

    // Too far behind (long stall: blocked Serial, debugger, etc.):
    // resynchronize instead of "catching up" at full speed, which
    // would be perceived as an unnatural jump forward.
    if (now > nextScanlineDeadlineUs + MAX_CATCHUP_US) {
        nextScanlineDeadlineUs = now;
        return;
    }

    while (time_us_64() < nextScanlineDeadlineUs) {
        tight_loop_contents();
    }
}
