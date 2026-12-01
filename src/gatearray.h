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
#include "memory.h"

// ============================================================
//  GATE ARRAY (40010) + CRTC 6845
//
//  Sources used for the implementation (explicitly verified):
//    - CPCWiki / Grimware: "The mighty CRTC 6845", "CRTC", "Gate Array"
//    - CAST C6845 datasheet (horizontal/vertical timing, cited by
//      neuro-sys.github.io "Notes on Video Display Units in Amstrad CPC")
//    - CRTC-to-CPC address-bus wiring diagram (MA0-9 on A1-A10,
//      RA0-2 on A11-A13, MA12-13 on A14-A15) from the same source
//
//  Stated simplification: CRTC is updated here once per scanline
//  (every 64us / 256 T-states at 4MHz), NOT dot-by-dot. This is
//  sufficient for vertical timing, interrupts, video addressing,
//  and dynamic screen dimensions (R1/R6/R9/R4/R5/R7/R12/R13 all
//  respected), but does NOT allow single-character "split raster"
//  tricks within a row (a dot-accurate CRTC synchronized 1:1 with
//  the renderer would be required, which is out of scope).
// ============================================================

// ---- CRTC registers (18) ------------------------------------------
static uint8_t crtcReg[18] = {
    63, 40, 46, 0x8E, 38, 0, 25, 30, 0, 7, 0, 0, 0x30, 0, 0, 0, 0, 0
};
static uint8_t crtcSelected = 0;

// ---- Live state of the address/timing generator -------------------
static uint8_t  crtcCharRow      = 0;      // current character row (0..R4)
static uint8_t  crtcRasterLine   = 0;      // raster line within character (RA, 0..R9)
static bool     crtcInVAdjust    = false;  // "vertical total adjust" phase (R5)
static uint8_t  crtcVAdjustCount = 0;
static uint16_t crtcMaActive     = 0x3000; // MA latched at frame start (from R12/R13)
static uint16_t crtcMaRowStart   = 0x3000; // MA at start of current row (14 bit)
static volatile bool frameReady = false;
static volatile uint16_t frameMaStart = 0x3000;

static volatile bool    crtcVsyncActive   = false;
static uint8_t           crtcVsyncLineCnt = 0;
static int8_t             crtcVsyncIntDelay = -1; // countdown "2 HSYNC after VSYNC" (-1 = inactive)

// ---- Gate Array -----------------------------------------------------
static volatile uint8_t  gaScreenMode   = 1;      // 0,1,2 (0 and 1 implemented)
static volatile uint8_t  gaPenSelected  = 0;       // 0-15 = pen, 16 = border
static volatile uint8_t  gaInk[17]      = {0};     // hardware color (0-26) for each pen + border
static volatile bool     gaIntPending   = false;   // pending INT request to the Z80
static uint8_t            gaHsyncCount   = 0;       // 6-bit counter (0-51) for an interrupt every 52 rows

// ============================================================
//  CRTC: register selection / data read-write
// ============================================================
inline void crtcSelectReg(uint8_t val) { crtcSelected = val & 0x1F; }
inline void crtcWriteData(uint8_t val) { if (crtcSelected < 18) crtcReg[crtcSelected] = val; }

// NOTE: on real hardware only some registers are readable
// (depending on the installed CRTC "type": registers 14,15,16,17 always;
// others depend on the installed type). Here all are readable for
// compatibility with more software: this is an intentionally
// permissive simplification relative to real hardware.
inline uint8_t crtcReadData() { return (crtcSelected < 18) ? crtcReg[crtcSelected] : 0xFF; }

// ============================================================
//  GATE ARRAY: command writes (0x7Fxx)
// ============================================================
inline void gateArrayWrite(uint8_t val) {
    uint8_t func = (val >> 6) & 0x03;
    switch (func) {
        case 0: // PENR - pen selection
            gaPenSelected = val & 0x1F; // 0-15 pen, 16 (bit4) = border
            break;
        case 1: // INKR - color for selected pen
            if (gaPenSelected <= 16) {
              gaInk[gaPenSelected] = val & 0x1F;
              //Serial.printf("INK: mode %d, pen=%d, col=%d\n", gaScreenMode, gaPenSelected, val & 0x1F);
            }
            break;
        case 2: // RMR - video mode + ROM banking + interrupt control
            gaScreenMode   = val & 0x03;
            lowerRomEnable = !(val & 0x04);
            upperRomEnable = !(val & 0x08);
            if (val & 0x10) gaHsyncCount = 0;   // bit4: reset interrupt counter (does NOT request INT)
            break;
        case 3: // MMR - RAM management (extended RAM banking, not implemented: base 64K only)
            break;
    }
}

// ============================================================
//  Periodic Gate Array interrupt (6-bit counter on HSYNC)
//  Fonte: CPCWiki/Grimware - "There is an internal 6-bit counter
//  incremented on each HSYNC. At 52 it wraps to 0 and fires INT.
//  After VSYNC is 'sensed' (here: 2 HSYNC after VSYNC begins), the
//  counter is cleared, and if its bit5 was 0 at that moment
//  (that is, value <32), an interrupt is ALSO generated."
// ============================================================
inline void gaHsyncTick() {
    gaHsyncCount++;
    if (gaHsyncCount >= 52) {
        gaHsyncCount = 0;
        gaIntPending = true;
    }
}

inline void gaVsyncSyncCheck() {
    // Called 2 HSYNC after VSYNC begins (see crtcTickScanline).
    if (gaHsyncCount < 32) gaIntPending = true;
    gaHsyncCount = 0;
}

// ============================================================
//  CRTC: start of a new vertical frame -> reload MA from R12/R13
//  (the datasheet: "whenever the CPU writes R12/R13, the Linear Address
//  Generator is updated at the start of the NEXT vertical frame")
// ============================================================
inline void crtcFrameStart() {
    crtcMaActive   = (((uint16_t)crtcReg[12] & 0x3F) << 8) | crtcReg[13];
    crtcMaRowStart = crtcMaActive;
    crtcCharRow    = 0;
    crtcRasterLine = 0;
}

inline void crtcInit() {
    crtcFrameStart();
    crtcVsyncActive = false;
    crtcVsyncLineCnt = 0;
    crtcVsyncIntDelay = -1;
    crtcInVAdjust = false;
    crtcVAdjustCount = 0;
    gaHsyncCount = 0;
    gaIntPending = false;
}

// ============================================================
//  CRTC: advance ONE scanline (called by core0 every 64us,
//  that is, every 256 T-states at 4MHz - see cpc464_pico.ino)
// ============================================================
inline void crtcTickScanline() {
    gaHsyncTick();

    if (!crtcInVAdjust) {
        crtcRasterLine++;
        if (crtcRasterLine > crtcReg[9]) {
            crtcRasterLine = 0;
            crtcCharRow++;
            crtcMaRowStart = (crtcMaRowStart + crtcReg[1]) & 0x3FFF;

            if (crtcCharRow == crtcReg[7] && !crtcVsyncActive) {
                crtcVsyncActive = true;
                crtcVsyncLineCnt = 0;
                crtcVsyncIntDelay = 2;
            }

            if (crtcCharRow > crtcReg[4]) {
                crtcCharRow = 0;
                crtcRasterLine = 0;
                if (crtcReg[5] > 0) {
                    crtcInVAdjust = true;
                    crtcVAdjustCount = 0;
                } else {
                    crtcFrameStart();
                    frameMaStart = crtcMaRowStart;   // <-- COPIA STABILE
                    frameReady = true;
                }
            }
        }
    } else {
        crtcVAdjustCount++;
        if (crtcVAdjustCount >= crtcReg[5]) {
            crtcInVAdjust = false;
            crtcFrameStart();
            frameMaStart = crtcMaRowStart;           // <-- COPIA STABILE
            frameReady = true;
        }
    }

    // VSYNC and interrupt handling (unchanged)
    if (crtcVsyncActive) {
        crtcVsyncLineCnt++;
        if (crtcVsyncLineCnt >= 16) crtcVsyncActive = false;
    }

    if (crtcVsyncIntDelay >= 0) {
        if (--crtcVsyncIntDelay < 0) gaVsyncSyncCheck();
    }
}

// ============================================================
//  Video memory address for a given character/scanline,
//  according to the actual CRTC->CPC address-bus wiring:
//    A15,A14 <- MA13,MA12  (16K page selection: *0x4000)
//    A13..A11 <- RA2..RA0  (raster line in character: *0x800)
//    A10..A1  <- MA9..MA0  (character position in row)
//    A0       <- CCLK      (1st/2nd byte of the character)
// ============================================================
inline uint16_t crtcVideoByteAddress(uint8_t ra, uint8_t charCol, uint8_t byteInChar) {
    uint16_t maChar = (crtcMaRowStart + charCol) & 0x3FFF;
    uint16_t page   = (maChar >> 12) & 0x03;
    uint16_t low10  = maChar & 0x03FF;
    return (page << 14) | ((uint16_t)(ra & 0x07) << 11) | (low10 << 1) | (byteInChar & 1);
}

// Current screen dimensions according to the active CRTC registers
// (used by the renderer for dynamic adaptation).
inline uint8_t crtcCharsPerRow()   { return crtcReg[1]; }        // R1 (characters/row)
inline uint8_t crtcCharRows()      { return crtcReg[6]; }        // R6 (visible character rows)
inline uint8_t crtcScanlinesPerCharRow() { return crtcReg[9] + 1; } // R9+1

// ============================================================
//  Palette hardware CPC (swapped)
// ============================================================

static const uint16_t cpcHwPalette[32] = {
    // 0      1      2      3      4      5      6      7
    0x1084, 0x1084, 0xF007, 0xF087, 0x1000, 0x10F0, 0x1004, 0x10F4,
    // 8      9      10     11     12     13     14     15
    0x10F0, 0xF087, 0xE0FF, 0xFFFF, 0x00F8, 0x1FF8, 0x00FC, 0x1FFC,
    // 16     17     18     19     20     21     22     23
    0x1000, 0xF007, 0xE007, 0xFF07, 0x0000, 0x1F00, 0xE003, 0x1F04,
    // 24     25     26     27     28     29     30     31
    0x1060, 0xF077, 0xE077, 0xFF77, 0x0060, 0x1F60, 0xE063, 0x1F64
};

// Compared with the official CPCWiki "Colour Palette" table; this is a
// 16-bit RGB565 swapped approximation with 32 positions (5-bit addressing:
// 2^5 = 32 values, some duplicates and no translation).

inline uint16_t gaColorRGB565(uint8_t penOrBorder) {
    uint8_t hw = gaInk[penOrBorder] & 0x1F;   // 0-31, no modulo/translation
    return cpcHwPalette[hw];
}
