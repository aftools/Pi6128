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

#ifndef CPC_MENU_H
#define CPC_MENU_H

#include <TFT_eSPI.h>
#include "joystick.h"

// ===== MENU ITEMS =====
enum MenuItem {
    MENU_BASIC = 0,
    MENU_GAME = 1,
    MENU_ITEMS_COUNT = 2
};

// ===== MENU ACTIONS =====
enum MenuAction {
    ACTION_NONE = 0,
    ACTION_START_BASIC = 1,
    ACTION_START_GAME = 2,
};

class CPCMenu {
public:
    CPCMenu(TFT_eSPI* display);
    
    // Initialize menu (draw everything).
    void begin();
    
    // Update the menu (call in loop).
    // Return ACTION_NONE until an item is selected.
    MenuAction update();
    
    // Draw the full menu.
    void draw();
    
    // Set logo (optional, call before begin()).
    void setLogo(const unsigned short* logoData, int width, int height);
    
private:
    TFT_eSPI* tft;
    
    // Logo
    const unsigned short* logo;
    int logoWidth;
    int logoHeight;
    bool hasLogo;
    
    // Menu state
    MenuItem selectedItem;
    MenuItem lastSelectedItem;
    
    // Debouncing joystick
    uint32_t lastJoyTime;
    static const uint32_t JOY_DEBOUNCE_MS = 200;
    
    // Drawing
    void drawBackground();
    void drawLogo();
    void drawMenuItems();
    void drawCredits();
    void drawMenuItem(MenuItem item, bool selected);
    
    // Position calculation
    int getMenuItemY(MenuItem item);
    
    // Menu text
    const char* getMenuItemText(MenuItem item);
};

#endif