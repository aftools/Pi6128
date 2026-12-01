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
#ifndef CPCGAMEBROWSER_H
#define CPCGAMEBROWSER_H

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <SD.h>
#include <LittleFS.h>
#include <TJpg_Decoder.h>
#include "../config.h"
#include "storage.h"

#define DISK_DIR "/Pi464"
#define JOY_DEBOUNCE_MS 200
#define MAX_SORTED_GAMES 200  // Maximum sorted array size

class CPCGameBrowser {
public:
    CPCGameBrowser(TFT_eSPI* display);
    ~CPCGameBrowser() { freeSortedFileList(); }  

    bool begin();
    
    void setLogo(const unsigned short* logoData, int width, int height);
    void draw();
    void nextGame();
    void prevGame();
    bool update(uint8_t joyState);
    String getDiskSelected();
    void setPath(const char* cpath);
    void setFileExt(const char* fext);
    
private:
    TFT_eSPI* tft;
    uint8_t sdCSPin;
    char browserPath[20] = {0};
    char browserExt[4] = {0};
    
    const unsigned short* logo;
    int logoWidth;
    int logoHeight;
    bool hasLogo;
    
    // Alphabetically sorted array
    int totalGames;
    int currentIndex;
    char currentFile[32];
    uint32_t lastJoyTime;
    bool needsRedraw;
    char** sortedFileNames;  // array of sorted names
    
    // filesystem
    File openFile(const char* path, const char* mode = "r");
    bool fileExists(const char* path);
    
    // Sorting and ordered access
    int countDiskFiles();
    bool buildSortedFileList();
    void freeSortedFileList();
    bool getFileAtIndex(int index, char* outName);
    
    // utility
    bool isDisk(const char* name);
    String getDisplayName(const char* filename);
    bool hasImageFile(const char* prgName);
    
    // Drawing
    void drawBackground();
    void drawLogo();
    void drawGameImage();
    void drawGameName();
    void drawArrows();
    void drawCredits();
    void showError(const char* msg);
    
    // callback TJpg_Decoder
    static bool tftOutput(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap);
    static TFT_eSPI* staticTFT;
};

#endif