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
 *
 * AY3891.h  –  AY-3-8910 (PSG) emulator for MSX on RP2040
 */
#pragma once
#include <Arduino.h>

// ============================================================
//  CPC keyboard matrix: 10 rows x 8 bits (active low = key pressed).
//  Defined ONCE in cpc464_pico.ino (with actual storage) and declared
//  here as extern because it is shared by sketch-included files
//  (keyboard_ps2.h, joystick.h) AND a separately compiled .cpp file
//  (AY3891.cpp): without "extern", each would get its own copy instead
//  of sharing the state.
// ============================================================
extern volatile uint8_t keyMatrix[10];
extern volatile uint8_t cpcKeyboardRowSel; 
extern volatile uint8_t kbdRow6Mask;   // ONLY keyboard contribution on row 6
extern volatile uint8_t joyRow6Mask;   // ONLY joystick contribution on row 6
