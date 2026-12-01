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
#include "../config.h"
#include "keyboard_matrix.h"

// Joystick 0: the CPC's ONLY real physical joystick (DB9 port).
// It occupies row 9 of the matrix, bits 0-5, without sharing with
// keyboard letters (bit7 of this row is Del, handled separately
// in keyboard.h - it does not interfere with the joystick).
// Row 6 (F/G/T/R/5/6) is instead "Joystick 1", the optional historic
// second stick, which almost no game reads: it must NOT be used for
// the main joystick.
#define JOY_ROW 9
enum { JOY_BIT_UP=0, JOY_BIT_DOWN=1, JOY_BIT_LEFT=2, JOY_BIT_RIGHT=3,
       JOY_BIT_FIRE2=4, JOY_BIT_FIRE1=5 };

// Bit mask for raw reading through readHardware(), independent
// from the CPC matrix layout (used, for example, in menus before starting
// the emulator). Active-low logic: bit=0 means "pressed".
enum {
    JOY_HW_UP    = 0x01,
    JOY_HW_DOWN  = 0x02,
    JOY_HW_LEFT  = 0x04,
    JOY_HW_RIGHT = 0x08,
    JOY_HW_FIRE  = 0x10,
};

inline void joystickInit() {
    pinMode(JOY_UP_PIN,    INPUT_PULLUP);
    pinMode(JOY_DOWN_PIN,  INPUT_PULLUP);
    pinMode(JOY_LEFT_PIN,  INPUT_PULLUP);
    pinMode(JOY_RIGHT_PIN, INPUT_PULLUP);
    pinMode(JOY_FIRE1_PIN, INPUT_PULLUP);
    pinMode(JOY_FIRE2_PIN, INPUT_PULLUP);
}

// Direct hardware reading, also usable outside the emulator loop
// (for example, to navigate a .dsk selection menu).
// Requires joystickInit() to have been called.
// Returns a byte with bit 0 for each pressed direction/fire input; default is 0xFF.
// The reported fire input is button 1 (JOY_FIRE1_PIN); if you need
// for fire2, read it separately (see joystickReadFire2()).
inline uint8_t joystickReadHardware() {
    uint8_t state = 0xFF;

    if (digitalRead(JOY_UP_PIN)    == LOW) state &= ~JOY_HW_UP;
    if (digitalRead(JOY_DOWN_PIN)  == LOW) state &= ~JOY_HW_DOWN;
    if (digitalRead(JOY_LEFT_PIN)  == LOW) state &= ~JOY_HW_LEFT;
    if (digitalRead(JOY_RIGHT_PIN) == LOW) state &= ~JOY_HW_RIGHT;
    if (digitalRead(JOY_FIRE1_PIN) == LOW) state &= ~JOY_HW_FIRE;

    return state;
}

// Separate reading of the second fire button.
inline bool joystickReadFire2() {
    return digitalRead(JOY_FIRE2_PIN) == LOW;
}

inline void joySetBit(uint8_t bit, bool active) {
    if (active) joyRow6Mask &= ~(1 << bit);
    else        joyRow6Mask |=  (1 << bit);
}

inline void joystickTask() {
    joySetBit(JOY_BIT_UP,    digitalRead(JOY_UP_PIN)    == LOW);
    joySetBit(JOY_BIT_DOWN,  digitalRead(JOY_DOWN_PIN)  == LOW);
    joySetBit(JOY_BIT_LEFT,  digitalRead(JOY_LEFT_PIN)  == LOW);
    joySetBit(JOY_BIT_RIGHT, digitalRead(JOY_RIGHT_PIN) == LOW);
    joySetBit(JOY_BIT_FIRE1, digitalRead(JOY_FIRE1_PIN) == LOW);
    joySetBit(JOY_BIT_FIRE2, digitalRead(JOY_FIRE2_PIN) == LOW);
    keyMatrix[JOY_ROW] = kbdRow6Mask & joyRow6Mask;
}