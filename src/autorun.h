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
#include <string.h>
#include <strings.h>
#include "Z80.h"
#include "memory.h"
#include "dsk.h"

// ============================================================
//  Autorun: heuristically selects the file to start and loads it
//  directly into RAM, bypassing BASIC/AMSDOS for the INITIAL file
//  (any files loaded at runtime by the game itself instead go
//  through the HLE in hle_cas.h).
//
//  This works ONLY for Binary files with a valid AMSDOS header
//  (the case for many commercial games with a binary loader).
						
//
//  KNOWN AND INTENTIONAL LIMITATION: BASIC files (type 0/1) are not
//  started automatically in this version. Doing so would require
//  knowing the exact address of the firmware system variables that
//  delimit the BASIC program text area (which depends on the ROM version)
//  and the exact tokenized format. It is intentionally left unimplemented
//  rather than inserting unverified addresses that could silently corrupt RAM.
																   
							
// ============================================================

inline bool autorunPickBootFile(AmsdosEntry& out) {
    AmsdosEntry list[DSK_MAX_LISTED_FILES];
    int n = currentDsk.listFiles(list, DSK_MAX_LISTED_FILES);
    if (n == 0) return false;

    // 1) DISC.BAS or DISC.BIN (the classic CPC autoboot convention)
    for (int i = 0; i < n; i++) {
        if (strcasecmp(list[i].name, "DISC") == 0 &&
            (strcasecmp(list[i].ext, "BAS") == 0 || strcasecmp(list[i].ext, "BIN") == 0)) {
            return currentDsk.findFile(list[i].name, list[i].ext, out);
        }
    }

    // 2) The only .BIN file (the most common case for games with a binary loader)
    int binIdx = -1, binCount = 0;
    for (int i = 0; i < n; i++) {
        if (strcasecmp(list[i].ext, "BIN") == 0) { binIdx = i; binCount++; }
    }
    if (binCount == 1) return currentDsk.findFile(list[binIdx].name, list[binIdx].ext, out);

    // 3) Only .BAS file (not automatically startable).
    int basIdx = -1, basCount = 0;
    for (int i = 0; i < n; i++) {
        if (strcasecmp(list[i].ext, "BAS") == 0) { basIdx = i; basCount++; }
    }
    if (basCount == 1) return currentDsk.findFile(list[basIdx].name, list[basIdx].ext, out);

    // 4) Fallback: first valid file found
    return currentDsk.findFile(list[0].name, list[0].ext, out);
}

inline bool autorunBoot(Z80& z80) {
    AmsdosEntry entry;
    if (!autorunPickBootFile(entry)) {
        Serial.println("[Autorun] Nessun file avviabile trovato sul disco");
        return false;
    }

    Serial.printf("[Autorun] File selezionato: %s.%s (%lu byte)\n",
                  entry.name, entry.ext, (unsigned long)entry.sizeBytes);

    uint8_t hdr[128] = {0};
    uint32_t gotHdr = currentDsk.readFile(entry, 0, hdr, min((uint32_t)128, entry.sizeBytes));

    uint16_t checksum = 0;
    for (int i = 0; i < 67; i++) checksum += hdr[i];
    bool validHeader = (gotHdr >= 69) && ((hdr[67] | (hdr[68] << 8)) == checksum);

    if (!validHeader) {
        Serial.println("[Autorun] Nessun header AMSDOS valido: avvio automatico non possibile per questo file");
        return false;
    }

    uint8_t  type      = hdr[18];
    uint16_t loadAddr  = hdr[21] | (hdr[22] << 8);
    uint16_t entryAddr = hdr[26] | (hdr[27] << 8);

    if (type != 2) {   // 0/1 = Basic, 2 = Binary
        Serial.printf("[Autorun] Tipo file %d (BASIC) non gestito automaticamente in questa versione\n", type);
        return false;
    }

    uint32_t len = entry.sizeBytes - 128;
    uint8_t buf[512];
    uint32_t done = 0;
    while (done < len) {
        uint32_t chunk = min((uint32_t)sizeof(buf), len - done);
        uint32_t got = currentDsk.readFile(entry, 128 + done, buf, chunk);
        if (got == 0) break;
        for (uint32_t i = 0; i < got; i++) memWrite((uint16_t)(loadAddr + done + i), buf[i]);
        done += got;
    }

    Serial.printf("[Autorun] Caricati %lu byte a %04X, salto a entry point %04X\n",
                  (unsigned long)done, loadAddr, entryAddr ? entryAddr : loadAddr);

    z80.setPC(entryAddr ? entryAddr : loadAddr);
    z80.setSP(0xC000);   // reasonable stack below screen area; adjust if the game expects otherwise

    return true;
}
