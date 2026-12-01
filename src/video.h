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
#include <TFT_eSPI.h>
#include "../config.h"
#include "memory.h"
#include "gatearray.h"
#include "perf.h"

extern volatile bool firmwareReady;
extern TFT_eSPI tft;

// ============================================================
//  RENDER CONFIGURATION
// ============================================================
// Number of scanlines grouped into one block/DMA transfer.
//   1   = original behavior (one line at a time) with double buffering.
//   8   = one char-row (recommended default): good RAM/overhead compromise,
//         25 transfers/frame instead of 200.
//   200 = entire frame in one pushPixelsDMA. RAM WARNING:
//         320*200*2 bytes = 125,000 bytes; the double buffer (required
//         for the CPU/DMA pipeline) would need twice that (~244KB),
//         which, added to emulated 64K CPC RAM + stack + the rest, does NOT
//         fit in a base RP2040 Pico (264KB total). With this value pipelining
//         is therefore lost: see the VIDEO_SINGLE_BUFFER note below if you
//         still want to try it.
#ifndef VIDEO_BLOCK_LINES
#define VIDEO_BLOCK_LINES 8
#endif

// If 1, use a SINGLE buffer (no ping-pong): useful only when
// VIDEO_BLOCK_LINES is large (for example, a full frame) and RAM does
// not allow double buffering.
// Always wait for DMA to finish before rewriting, eliminating
// CPU-decode / DMA-transfer overlap.
#ifndef VIDEO_SINGLE_BUFFER
#define VIDEO_SINGLE_BUFFER 0
#endif

// Frameskip dedicated ONLY to display updates. It does not affect the
// CPU or audio, which continue at their real timing on core0: only the
// pushPixelsDMA of some frames is skipped here.
// 0 = no skip. N = draw 1 frame every N+1 (for example, 1 halves
// the video framerate).
#ifndef VIDEO_FRAME_SKIP
#define VIDEO_FRAME_SKIP 1
#endif

#if VIDEO_SINGLE_BUFFER
static uint16_t blockBuf[1][CPC_SCREEN_W * VIDEO_BLOCK_LINES];
#else
static uint16_t blockBuf[2][CPC_SCREEN_W * VIDEO_BLOCK_LINES];
#endif
static uint8_t  blockBufIdx = 0;

inline void videoInit() {
    tft.init();
    tft.initDMA();
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    tft.setSwapBytes(false);
}

// --- Decoder pixel  ---

inline void decodeMode1Byte(uint8_t b, uint16_t *dst) {
    uint8_t p0 = ((b >> 3) & 1) << 1 | ((b >> 7) & 1);
    uint8_t p1 = ((b >> 2) & 1) << 1 | ((b >> 6) & 1);
    uint8_t p2 = ((b >> 1) & 1) << 1 | ((b >> 5) & 1);
    uint8_t p3 = ((b >> 0) & 1) << 1 | ((b >> 4) & 1);
    dst[0] = gaColorRGB565(p0);
    dst[1] = gaColorRGB565(p1);
    dst[2] = gaColorRGB565(p2);
    dst[3] = gaColorRGB565(p3);
}

inline void decodeMode0Byte(uint8_t b, uint16_t *dst) {
    uint8_t p0 = ((b>>1)&1)<<3 | ((b>>5)&1)<<2 | ((b>>3)&1)<<1 | ((b>>7)&1);
    uint8_t p1 = ((b>>0)&1)<<3 | ((b>>4)&1)<<2 | ((b>>2)&1)<<1 | ((b>>6)&1);
    uint16_t c0 = gaColorRGB565(p0);
    uint16_t c1 = gaColorRGB565(p1);
    dst[0] = c0; dst[1] = c0; dst[2] = c1; dst[3] = c1;
}

// ============================================================
//  Block rendering with true double buffering (or single, see
//  VIDEO_SINGLE_BUFFER) and optional video-only frameskip.
// ============================================================
inline void renderBufferedFrame() {
    if (!firmwareReady) return;
    if (!frameReady) return;
    frameReady = false;               // consume the frame either way

#if VIDEO_FRAME_SKIP > 0
    static uint8_t skipCounter = 0;
    if (skipCounter < VIDEO_FRAME_SKIP) {
        skipCounter++;
        perf.videoSkipped++;
        return;                       // frame consumed but not drawn
    }
    skipCounter = 0;
#endif

    uint32_t tStart = micros();

    // ---- Copy CRTC parameters locally ----
    uint8_t  charsPerRow = crtcReg[1];
    uint8_t  charRows    = crtcReg[6];
    uint8_t  scanPerRow  = crtcReg[9] + 1;
    uint16_t maRowStart  = frameMaStart;
    uint8_t  mode        = gaScreenMode;

    int screenW = min((int)charsPerRow * 8, (int)CPC_SCREEN_W);
    int screenH = min((int)charRows * scanPerRow, (int)CPC_SCREEN_H);
    int visibleChars = screenW / 8;

    int displayW = tft.width();
    int displayH = tft.height();
    int xOff = (displayW - screenW) / 2;
    int yOff = (displayH - screenH) / 2;

    tft.startWrite();
    tft.setAddrWindow(xOff, yOff, screenW, screenH);

    int line = 0;
    for (int charRow = 0; charRow < charRows && line < screenH; charRow++) {
        uint16_t rowBase = (maRowStart + charRow * charsPerRow) & 0x3FFF;

        for (int ra = 0; ra < scanPerRow && line < screenH; ra++, line++) {

            // Start of a new block: wait for the buffer to finish the
            // previous transfer before overwriting it.
            // If DMA has already finished, dmaWait()
            // returns immediately: no cost when video keeps up.
            if ((line % VIDEO_BLOCK_LINES) == 0) {
                tft.dmaWait();
            }

            uint16_t *dst = blockBuf[blockBufIdx] + (line % VIDEO_BLOCK_LINES) * screenW;

            for (int c = 0; c < visibleChars; c++) {
                uint16_t maChar = (rowBase + c) & 0x3FFF;
                uint16_t page   = (maChar >> 12) & 0x03;
                uint16_t low10  = maChar & 0x03FF;
                uint16_t addr0  = (page << 14) | ((uint16_t)(ra & 0x07) << 11) | (low10 << 1);
                uint16_t addr1  = addr0 | 1;

                if (mode == 1) {
                    decodeMode1Byte(ram[addr0], dst + c * 8);
                    decodeMode1Byte(ram[addr1], dst + c * 8 + 4);
                } else {
                    decodeMode0Byte(ram[addr0], dst + c * 8);
                    decodeMode0Byte(ram[addr1], dst + c * 8 + 4);
                }
            }

            bool blockFull = ((line + 1) % VIDEO_BLOCK_LINES) == 0;
            bool lastLine  = (line + 1) == screenH;
            if (blockFull || lastLine) {
                int linesInBlock = (line % VIDEO_BLOCK_LINES) + 1;
                tft.pushPixelsDMA(blockBuf[blockBufIdx], screenW * linesInBlock);
                #if !VIDEO_SINGLE_BUFFER
                    blockBufIdx ^= 1;      // ping-pong: decode the next block in the other buffer WHILE this one is in DMA
                #else
                    tft.dmaWait();         // singolo buffer: serializza
                #endif
            }
        }
    }

    tft.dmaWait();
    tft.endWrite();

    perf.videoBusyUs += micros() - tStart;
    perf.videoFrames++;
}

// Alias to avoid changing loop1() in the .ino.
inline void renderFrame() { renderBufferedFrame(); }