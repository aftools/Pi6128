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
#include "CPCMenu.h"

CPCMenu::CPCMenu(TFT_eSPI* display) {
    tft = display;
    
    selectedItem = MENU_BASIC;
    lastSelectedItem = MENU_BASIC;
    lastJoyTime = 0;
    
    logo = nullptr;
    logoWidth = 0;
    logoHeight = 0;
    hasLogo = false;
}

void CPCMenu::setLogo(const unsigned short* logoData, int width, int height) {
    logo = logoData;
    logoWidth = width;
    logoHeight = height;
    hasLogo = (logo != nullptr);
}

void CPCMenu::begin() {
    Serial.println("CPCMenu: Init...");
    draw();
}

void CPCMenu::draw() {
    drawBackground();
    drawLogo();
    drawMenuItems();
    drawCredits();
}

void CPCMenu::drawBackground() {
    tft->fillScreen(0x000F);
}

void CPCMenu::drawLogo() {
    if (!hasLogo) {
        // If there is no logo, show the text "CPC 464".
        tft->setTextColor(TFT_CYAN);
        tft->setTextSize(3);
        tft->setTextDatum(TC_DATUM); // Top Center
        tft->drawString("CPC 464", 160, 20);
        return;
    }
    
    // Center the logo horizontally.
    int logoX = (320 - logoWidth) / 2;
    int logoY = 20;
    
    // Enable byte swapping for RGB565.
    //tft->setSwapBytes(true);
    tft->pushImage(logoX, logoY, logoWidth, logoHeight, logo, 0x0000);
    //tft->setSwapBytes(false);  // restore for other uses
}

void CPCMenu::drawCredits() {
    tft->setTextSize(1);
    tft->setTextColor(TFT_CYAN); 
    tft->setTextDatum(BR_DATUM); // bottom right (BR)
    tft->drawString("@IV AMSTRAD CPC emulator", 315, 235);
}

void CPCMenu::drawMenuItems() {
    for (int i = 0; i < MENU_ITEMS_COUNT; i++) {
        drawMenuItem((MenuItem)i, i == selectedItem);
    }
}

void CPCMenu::drawMenuItem(MenuItem item, bool selected) {
    int y = getMenuItemY(item);
    const char* text = getMenuItemText(item);
    
    // Clear the item area (for updating).
    tft->fillRect(0, y - 2, 320, 26, 0x000F); //blue
    
    // Text size
    tft->setTextSize(2);
    tft->setTextDatum(TC_DATUM); // top center (TC)
    
    if (selected) {
        // Selected item: draw '>' before the text.
        tft->setTextColor(0xFFE0); //yellow
        
        // Calculate the position of '>'.
        int textWidth = strlen(text) * 12; // approximate width
        int cursorX = (320 - textWidth) / 2 - 20; // 20px before the text.
        
        tft->drawString(">", cursorX, y);
        tft->drawString(text, 160, y);
    } else {
        // Unselected item.
        tft->setTextColor(TFT_CYAN);
        tft->drawString(text, 160, y);
    }
}

int CPCMenu::getMenuItemY(MenuItem item) {
    // Logo ends around Y=100 (20 + logo height).
    // Start the menu at Y=110.
    int startY = 110;
    int spacing = 35;
    
    return startY + (item * spacing);
}

const char* CPCMenu::getMenuItemText(MenuItem item) {
    switch (item) {
        case MENU_BASIC:
            return "START BASIC";
        case MENU_GAME:
            return "LOAD DISK";
        default:
            return "???";
    }
}

MenuAction CPCMenu::update() {
    // Leggi joystick
    uint8_t joyState = joystickReadHardware();
    
    // Debouncing: ignore input that is too fast.
    uint32_t now = millis();
    if (now - lastJoyTime < JOY_DEBOUNCE_MS) {
        return ACTION_NONE;
    }
    
    // UP: previous selection.
    if (!(joyState & 0x01)) {  // Bit 0 = UP
        lastJoyTime = now;
        
        if (selectedItem > 0) {
            selectedItem = (MenuItem)(selectedItem - 1);
        } else {
            selectedItem = (MenuItem)(MENU_ITEMS_COUNT - 1); // Wrap around
        }
        
        // Redraw only if changed.
        if (selectedItem != lastSelectedItem) {
            drawMenuItem(lastSelectedItem, false);
            drawMenuItem(selectedItem, true);
            lastSelectedItem = selectedItem;
        }
        
        return ACTION_NONE;
    }
    
    // DOWN: next selection.
    if (!(joyState & 0x02)) {  // Bit 1 = DOWN
        lastJoyTime = now;
        
        if (selectedItem < MENU_ITEMS_COUNT - 1) {
            selectedItem = (MenuItem)(selectedItem + 1);
        } else {
            selectedItem = (MenuItem)0; // Wrap around
        }
        
        // Redraw only if changed.
        if (selectedItem != lastSelectedItem) {
            drawMenuItem(lastSelectedItem, false);
            drawMenuItem(selectedItem, true);
            lastSelectedItem = selectedItem;
        }
        
        return ACTION_NONE;
    }
    
    // FIRE: confirm selection.
    if (!(joyState & 0x10)) {  // Bit 4 = FIRE
        lastJoyTime = now;
        
        // Visual feedback: blink
        drawMenuItem(selectedItem, false);
        delay(100);
        drawMenuItem(selectedItem, true);
        delay(100);
        
        // Return the corresponding action.
        switch (selectedItem) {
            case MENU_BASIC:
                return ACTION_START_BASIC;
            case MENU_GAME:
                return ACTION_START_GAME;
            default:
                return ACTION_NONE;
        }
    }
    
    return ACTION_NONE;
}