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
//#include "cpc464rom.h"
#include "cpc6128rom.h"
#include "amsdosrom.h"
// Physical 64K RAM (always present, even beneath ROM: writes always
// go to RAM, while reads are "covered" by ROM when enabled).
static uint8_t ram[65536];

// Banking state, controlled by the Gate Array (function 0xC0, see gatearray.h).
static volatile bool lowerRomEnable = true;   // 0x0000-0x3FFF
static volatile bool upperRomEnable = true;   // 0xC000-0xFFFF

// Selected upper ROM number through port &DFxx
// (bit13=0, write-only). Standard CPC convention: 0=BASIC,
// 7=AMSDOS (see cpctech.cpcwiki.de/docs/exprom.html). Any unsupported
// number falls back to BASIC, as on real hardware when an unconnected
// ROM is selected.
static volatile uint8_t upperRomSelect = 0;
inline void memoryInit() {
    memset(ram, 0, sizeof(ram));
}

// Attach to I/O decoding for port &DFxx (bit13==0), write-only:
// see the integration instructions in the .ino file.
inline void romSelectWrite(uint8_t val) {
    upperRomSelect = val;
}
// ---- Callbacks for the Z80 class ----
inline uint8_t memRead(uint16_t addr) {
    if (addr < 0x4000 && lowerRomEnable) {
        return cpcrom[addr];                 // OS ROM (first 16K of rom file)
    }
    if (addr >= 0xC000 && upperRomEnable) {
        if (upperRomSelect == 7) {
            return amsdosRom[addr - 0xC000];
        }					  
        return cpcrom[0x4000 + (addr - 0xC000)]; // BASIC ROM (second 16K part of rom file)
    }
    return ram[addr];
}

inline void memWrite(uint16_t addr, uint8_t data) {
    // RAM is always writable, even when covered by ROM during reads.
    ram[addr] = data;
}
