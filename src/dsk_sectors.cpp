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
#include "dsk_sectors.h"
#include <string.h>

DskImage2 currentDsk2;

bool DskImage2::mount(const char* path) {
    _mounted = false;
    for (auto& t : _tracks) t = Dsk2Track();

    _file = storageOpen(path);
    if (!_file) {
        Serial.printf("[DSK2] impossibile aprire %s\n", path);
        return false;
    }

    uint8_t header[256];
    if (_file.read(header, 256) != 256) {
        Serial.println("[DSK2] errore lettura header disco");
        return false;
    }

    // Check whether the first bytes are "EXTENDED".
    _extended = (memcmp(header, "EXTENDED", 8) == 0);
    bool standardOk = (memcmp(header, "MV - CPC", 8) == 0);
    if (!_extended && !standardOk) {
        Serial.println("[DSK2] Header non riconosciuto: non e' un file .dsk valido");
        return false;
    }

    _numTracks = header[0x30];
    _numSides  = header[0x31];
    uint16_t standardTrackSize = header[0x32] | (header[0x33] << 8);

    uint16_t totalSlots = (uint16_t)_numTracks * (uint16_t)_numSides;
    if (totalSlots > DSK2_MAX_TRACKS) {
        Serial.printf("[DSK2] %d tracce*lati superano il limite interno (%d)\n", totalSlots, DSK2_MAX_TRACKS);
        return false;
    }

    // Use the file's own size to determine its maximum size.
    uint32_t fileSize = _file.size();

    uint32_t offset = 256;   // after the main header
    uint8_t  slot = 0;

    for (uint16_t t = 0; t < totalSlots; t++) {
        if (offset >= fileSize) break;

        uint32_t trackSize = _extended
            ? ((uint32_t)header[0x34 + t] * 256)
            : standardTrackSize;

        if (trackSize == 0) continue;   // Unformatted track: occupies no space in the file.

        if (!readTrackInfo(slot, offset, trackSize)) {
            Serial.printf("[DSK2] errore lettura track-info allo slot %d (offset file %lu)\n",
                          slot, (unsigned long)offset);
            return false;
        }
        slot++;
        offset += trackSize;
    }

    _mounted = true;
    Serial.printf("[DSK2] montato: %d tracce, %d lato/i, %s, %d tracce/lati effettivi letti\n",
                  _numTracks, _numSides, _extended ? "EXTENDED" : "standard", slot);
    return true;
}

bool DskImage2::readTrackInfo(uint8_t slot, uint32_t trackFileOffset, uint32_t trackByteSize) {
    uint8_t hdr[256];
    if (!_file.seek(trackFileOffset)) return false;
    if (_file.read(hdr, 256) != 256) return false;

    Dsk2Track& trk = _tracks[slot];
    trk.trackNum   = hdr[0x10];
    trk.sideNum    = hdr[0x11];
    trk.numSectors = hdr[0x15];
    if (trk.numSectors > DSK2_MAX_SECTORS) trk.numSectors = DSK2_MAX_SECTORS;
    trk.present    = true;

    uint32_t sectorDataOffset = trackFileOffset + 256;

    for (uint8_t s = 0; s < trk.numSectors; s++) {
        uint8_t* si = hdr + 0x18 + s * 8;
        uint8_t  C = si[0], H = si[1], R = si[2], N = si[3];
        uint8_t  st1 = si[4], st2 = si[5];
        uint16_t actualLen = si[6] | (si[7] << 8);

        // For Extended DSK, the ACTUAL length comes from the
        // The "actual data length" field in sector info (may differ from
        // 128<<N on copy-protected disks); standard DSK always uses
        // 128<<N.
        uint16_t dataLen = _extended ? actualLen : (uint16_t)(128 << N);

        Dsk2Sector& sec = trk.sectors[s];
        sec.C = C; sec.H = H; sec.R = R; sec.N = N;
        sec.st1 = st1; sec.st2 = st2;
        sec.fileOffset = sectorDataOffset;
        sec.length     = dataLen;

        sectorDataOffset += dataLen;
    }

    return true;
}

const Dsk2Track* DskImage2::findTrack(uint8_t track, uint8_t side) {
    for (uint8_t i = 0; i < DSK2_MAX_TRACKS; i++) {
        if (_tracks[i].present && _tracks[i].trackNum == track && _tracks[i].sideNum == side) {
            return &_tracks[i];
        }
    }
    return nullptr;
}

const Dsk2Sector* DskImage2::findSector(uint8_t track, uint8_t side, uint8_t R) {
    const Dsk2Track* trk = findTrack(track, side);
    if (!trk) return nullptr;
    for (uint8_t i = 0; i < trk->numSectors; i++) {
        if (trk->sectors[i].R == R) return &trk->sectors[i];
    }
    return nullptr;
}

uint16_t DskImage2::readSectorData(const Dsk2Sector& sec, uint8_t* dest, uint16_t maxLen) {
    uint16_t toRead = min(sec.length, maxLen);
    if (!_file.seek(sec.fileOffset)) return 0;
    return (uint16_t)_file.read(dest, toRead);
}
