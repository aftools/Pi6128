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
#include "AY3891.h"
#include "gatearray.h"   // per crtcVsyncActive
#include "keyboard_matrix.h"  

extern volatile uint8_t keyMatrix[10];
extern AY3891 ay;

// PPI internal registers
static uint8_t ppiPortA_out = 0;   // value written to Port A (output)
static uint8_t ppiPortA_in  = 0;   // value read from Port A (input, from PSG)
static uint8_t ppiPortB     = 0;   // value written to Port B (output)
static uint8_t ppiPortC     = 0;   // value written to Port C (output)

inline void applyPsgControl() {
    bool bdir = ppiPortC & 0x80;
    bool bc1  = ppiPortC & 0x40;
    uint8_t sel = (bdir << 1) | bc1;
    switch (sel) {
        case 0: /* inactive */ break;
        case 1: ppiPortA_in = ay.readData(); break;
        case 2: ay.writeData(ppiPortA_out); break;
        case 3: ay.selectRegister(ppiPortA_out); break;
    }
}


inline uint8_t ppiReadPortB() {
    uint8_t val = 0b01110000;
    if (crtcVsyncActive) val |= 0x01;
    return val;
}

inline void ppiWritePortA(uint8_t val) { 
    ppiPortA_out = val;
    //Serial.printf("PortA<=%02X\n", val);
}

inline void ppiWritePortB(uint8_t val) { 
    ppiPortB = val; 
}

inline void ppiWritePortC(uint8_t val) {
    ppiPortC = val;
    cpcKeyboardRowSel = val & 0x0F;   // keyboard row selected directly by PC0-3

    bool bdir = val & 0x80;
    bool bc1  = val & 0x40;
    uint8_t sel = (bdir << 1) | bc1;
    switch (sel) {
        case 0: break;
        case 1: ppiPortA_in = ay.readData(); break;
        case 2: ay.writeData(ppiPortA_out);  break;
        case 3: ay.selectRegister(ppiPortA_out); break;
    }
}


inline uint8_t ppiReadPortA() { 
    return ppiPortA_in;   // return the value read from the PSG
}

inline uint8_t ppiReadPortC() {
    // Reuse the same row already selected through Port C (see
    // ppiWritePortC: cpcKeyboardRowSel = val & 0x0F), the same
    // mechanism AY3891::readData() uses for register 14.
    //
    // HARDWARE NOTE: on a real CPC, reading Port C returns the
    // INPUT pin state (cassette in, expansion, not keyboard data):
    // keyboard data is read from Port A through the PSG (reg.14),
    // not here. This function remains as a fallback.
    if (cpcKeyboardRowSel >= 10) return 0xFF;
    return keyMatrix[cpcKeyboardRowSel];
}

inline void ppiWriteControl(uint8_t val) {
    if (val & 0x80) {
        // Mode Set (e.g. 0x82) - CPC firmware always uses mode 0; nothing else is needed.
        return;
    }
    // Bit Set/Reset on Port C: bit7=0, bits 3-1=bit number, bit0=set/reset
    uint8_t bitNum = (val >> 1) & 0x07;
    if (val & 0x01) ppiPortC |=  (1 << bitNum);
    else            ppiPortC &= ~(1 << bitNum);

    applyPsgControl();
}
