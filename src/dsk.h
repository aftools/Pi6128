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
//  .dsk image parser (standard CPCEMU format) + AMSDOS directory
//
//  KNOWN LIMITATIONS (intentional, to keep the code reliable and verified):
//    - STANDARD DSK format only (not variable-length Extended DSK).
//      Extended DSK is detected and rejected with a clear message instead
//      of being read incorrectly.
//    - Single-sided disks only.
//    - AMSDOS "Data" format only (R sectors = 0xC1..0xC9, 9 sectors
//      of 512 bytes per track, directory in the first 4 sectors of
//      track 0, 1KB blocks). This is the standard format used by the
//      vast majority of single-load/disk commercial games (verified
//      byte-for-byte on one example). The "System" format (CP/M boot,
//      R sectors = 0x41..0x49 on track 0/1) is not handled; if needed,
//      it must be added later as a separate case, since it may use a
//      different block layout.
// ============================================================

#define DSK_MAX_TRACKS            42
#define DSK_MAX_SECTORS_PER_TRACK 12
#define DSK_DIR_ENTRIES           64
#define DSK_MAX_BLOCKS_PER_FILE   128   // up to 128KB per file (ample margin)
#define DSK_MAX_LISTED_FILES      32

struct DskSector {
    uint8_t  R;
    uint32_t fileOffset;
    uint16_t size;
};

struct DskTrack {
    uint8_t   numSectors;
    DskSector sectors[DSK_MAX_SECTORS_PER_TRACK];
};

struct AmsdosEntry {
    bool     valid = false;
    char     name[9]  = {0};   // no spaces, null-terminated
    char     ext[4]   = {0};
    uint8_t  user      = 0;
    uint32_t sizeBytes = 0;
    uint16_t numBlocks = 0;
    uint16_t blocks[DSK_MAX_BLOCKS_PER_FILE];
};

class DskImage {
public:
    bool mount(const char* path);
    bool isMounted() const { return _mounted; }

    // Case-insensitive search; name/ext without spaces (e.g. "PACLAND","BIN").
    bool findFile(const char* name, const char* ext, AmsdosEntry& out);

    // Read up to 'len' bytes from the file (0-based offset, including the header
    // if present). Return the actual number of bytes read.
    uint32_t readFile(const AmsdosEntry& entry, uint32_t offset, uint8_t* dest, uint32_t len);

    // List files (one entry per file, extent 0). Useful for autorun
    // heuristics and debugging/future menu selection.
    int listFiles(AmsdosEntry* outArray, int maxEntries);

private:
    fs::File _file;
    bool     _mounted   = false;
    uint8_t  _numTracks = 0;
    uint8_t  _numSides  = 1;
    DskTrack _tracks[DSK_MAX_TRACKS];
    uint8_t  _rawDir[2048];

    bool     readTrackInfo(uint8_t track, DskTrack& out, uint32_t trackFileOffset);
    bool     readSectorByR(uint8_t track, uint8_t R, uint8_t* dest, uint16_t maxLen);
    uint16_t blockSizeBytes() const { return 1024; }
};

extern DskImage currentDsk;
