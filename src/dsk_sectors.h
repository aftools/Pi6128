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
#include "storage.h"

// ============================================================
//  DskImage2 — real FDC + AMSDOS.
//
//  The Pico cannot load the entire disk into memory
//  (disks can be 200KB+ against ~264KB total SRAM,
//  already used by Z80/video/audio RAM).
//  Instead, at mount time we build only an INDEX (position and
//  length of each sector within the file), and read the actual data
//  on demand with seek()+read() when the FDC requests it.
//
//  Supports both standard and EXTENDED DSK (variable track size via
//  table, sector length taken from the "actual data length" field
//  instead of only the N code). This matters for protected disks
//  that declare an N different from the actual physical size, exactly
//  the case the HLE version could not handle.
// ============================================================

#define DSK2_MAX_TRACKS   84   // fino a 42 tracce x 2 lati
#define DSK2_MAX_SECTORS  16

struct Dsk2Sector {
    uint8_t  C = 0, H = 0, R = 0, N = 0;
    uint8_t  st1 = 0, st2 = 0;
    uint32_t fileOffset = 0;
    uint16_t length = 0;
};

struct Dsk2Track {
    bool       present    = false;
    uint8_t    trackNum   = 0;
    uint8_t    sideNum    = 0;
    uint8_t    numSectors = 0;
    Dsk2Sector sectors[DSK2_MAX_SECTORS];
};

class DskImage2 {
public:
    bool mount(const char* path);
    bool isMounted() const { return _mounted; }
    uint8_t numTracks() const { return _numTracks; }
    uint8_t numSides()  const { return _numSides; }

    // Find a data-sector descriptor (track,side,R). Does not read
    // data, only metadata (useful for Read ID and for knowing the
    // length before allocating a buffer).
    const Dsk2Sector* findSector(uint8_t track, uint8_t side, uint8_t R);

    // Find a track (useful for Read ID: returns the first sector).
    const Dsk2Track* findTrack(uint8_t track, uint8_t side);

    // Read data from a sector already found with findSector().
    // Returns the number of bytes actually read (min(sector.length, maxLen)).
    uint16_t readSectorData(const Dsk2Sector& sec, uint8_t* dest, uint16_t maxLen);

private:
    fs::File  _file;
    bool      _mounted  = false;
    bool      _extended = false;
    uint8_t   _numTracks = 0;
    uint8_t   _numSides  = 1;
    Dsk2Track _tracks[DSK2_MAX_TRACKS];

    bool readTrackInfo(uint8_t slot, uint32_t trackFileOffset, uint32_t trackByteSize);
};

extern DskImage2 currentDsk2;
