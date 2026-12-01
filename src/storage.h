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
#include "../config.h"
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <LittleFS.h>

// ============================================================
//  Storage: SD on a dedicated SPI1 bus (as in PiMSX) with LittleFS fallback.
//
//  The reason for this choice is the same as in PiMSX: TFT_eSPI
//  uses SPI0, and keeping the SD card on SPI1 avoids
//  interference/contention between video and disk loading.
//
//  Both SD.h and LittleFS.h, on Earle Philhower's RP2040 core,
//  implement the fs::FS / fs::File interface: the rest of the
//  code can therefore use fs::File identically regardless of
//  the backend actually active.
// ============================================================

enum class StorageBackend { NONE, SD_CARD, FLASH_LITTLEFS };

extern StorageBackend activeStorage;
extern char selectedDiskPath[128];

// Same logic as MSXLoader::initSD(): explicitly configure SPI1 pins
// (RX=MISO, TX=MOSI, SCK, CS) before starting the bus,
// so the SD card remains isolated from the display's SPI0 bus.
inline bool storageInitSD() {
    SPI1.setRX(SD_MISO_PIN);
    SPI1.setTX(SD_MOSI_PIN);
    SPI1.setSCK(SD_SCLK_PIN);
    SPI1.setCS(SD_CS_PIN);
    SPI1.begin();
    delay(100);   // same margin as MSXLoader; SD needs time after bus power-up
    const uint32_t SD_SPI_CLOCK = 10000000; // 10 MHz
    return SD.begin(SD_CS_PIN, SD_SPI_CLOCK, SPI1);
}

inline bool storageInit() {
    Serial.println("[Storage] Inizializzazione SD (SPI1, dedicata, separata dal display su SPI0)...");
    if (storageInitSD()) {
        activeStorage = StorageBackend::SD_CARD;
        Serial.println("[Storage] SD card OK (SPI1)");
        return true;
    }

    Serial.println("[Storage] SD non trovata o non inizializzabile, provo LittleFS...");
    if (LittleFS.begin()) {
        activeStorage = StorageBackend::FLASH_LITTLEFS;
        Serial.println("[Storage] LittleFS OK (fallback su flash interna)");
        return true;
    }

    Serial.println("[Storage] ERRORE: nessuno storage disponibile (ne' SD ne' LittleFS)");
    activeStorage = StorageBackend::NONE;
    return false;
}

inline fs::File storageOpen(const char* path) {
    switch (activeStorage) {
        case StorageBackend::SD_CARD:
            return SD.open(path, FILE_READ);
        case StorageBackend::FLASH_LITTLEFS:
            return LittleFS.open(path, "r");
        default:
            return fs::File();
    }
}

inline bool storageFileExist(const char* path) {
    switch (activeStorage) {
        case StorageBackend::SD_CARD:
            return SD.exists(path);
        case StorageBackend::FLASH_LITTLEFS:
            return LittleFS.exists(path);
        default:
            return false;
    }
    return false;
}


inline void setSelectedDisk(const char* path) {
    if (path) {
        strncpy(selectedDiskPath, path, sizeof(selectedDiskPath) - 1);
        selectedDiskPath[sizeof(selectedDiskPath) - 1] = '\0';
        Serial.printf("Game selected: %s\n", selectedDiskPath);
    }
}


inline const char* storageName() {
    switch (activeStorage) {
        case StorageBackend::SD_CARD:        return "SD (SPI1)";
        case StorageBackend::FLASH_LITTLEFS: return "LittleFS";
        default:                              return "nessuno";
    }
}

// Counterpart to MSXLoader::closeFilesystem().
inline void storageEnd() {
    if (activeStorage == StorageBackend::SD_CARD) {
        SD.end();
        SPI1.end();
        Serial.println("[Storage] SD chiusa (SPI1 rilasciata)");
    }
    activeStorage = StorageBackend::NONE;
}