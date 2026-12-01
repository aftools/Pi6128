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

// ============================================================
//  Minimal instrumentation for comparing CPU / audio / video
//  relative to the real-time budget (PAL = 20000us/frame at 50Hz).
//
//  Note: cpuBusyUs/audioBusyUs are written only by core0,
//  videoBusyUs/videoFrames/videoSkipped only by core1. The report is
//  read by core0: on RP2040 a single 32-bit read/write is atomic,
//  so no mutex is needed for statistics that are purely indicative.
// ============================================================

struct PerfStats {
    volatile uint32_t cpuBusyUs    = 0;   // tempo in z80.step() [core0]
    volatile uint32_t audioBusyUs  = 0;   // tempo in ay.update() [core0]
    volatile uint32_t videoBusyUs  = 0;   // tempo in renderFrame() [core1]
    volatile uint32_t videoFrames  = 0;   // frame realmente disegnati
    volatile uint32_t videoSkipped = 0;   // frame saltati per VIDEO_FRAME_SKIP
};

extern PerfStats perf;

#ifndef PERF_REPORT_INTERVAL_MS
#define PERF_REPORT_INTERVAL_MS 1000
#endif

// Da chiamare una volta per iterazione di loop() (core0).
inline void perfMaybeReport() {
    static uint32_t lastReport = 0;
    uint32_t now = millis();
    if (now - lastReport < PERF_REPORT_INTERVAL_MS) return;
    uint32_t elapsedMs = now - lastReport;
    lastReport = now;

    uint32_t cpuUs   = perf.cpuBusyUs;    perf.cpuBusyUs    = 0;
    uint32_t audioUs = perf.audioBusyUs;  perf.audioBusyUs  = 0;
    uint32_t vidUs   = perf.videoBusyUs;  perf.videoBusyUs  = 0;
    uint32_t frames  = perf.videoFrames;  perf.videoFrames  = 0;
    uint32_t skipped = perf.videoSkipped; perf.videoSkipped = 0;

    uint32_t budgetUs = elapsedMs * 1000UL;
    if (budgetUs == 0) return;

    Serial.printf(
        "[PERF] cpu=%2lu%%  audio=%2lu%%  video=%2lu%%  (%lu fps, %lu skip)  window=%lums\n",
        (unsigned long)(100UL * cpuUs   / budgetUs),
        (unsigned long)(100UL * audioUs / budgetUs),
        (unsigned long)(100UL * vidUs   / budgetUs),
        (unsigned long)frames,
        (unsigned long)skipped,
        (unsigned long)elapsedMs);
}

// Macro comode per misurare un blocco senza riscrivere micros() ogni volta.
#define PERF_TIME(counter, code) do \
    { \
        uint32_t _t0 = micros(); \
        code; \
        counter += micros() - _t0; \
    } while (0)
    