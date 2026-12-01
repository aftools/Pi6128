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
/*
 * PS/2 driver for Raspberry Pi Pico
 *
 * Uses interrupts on the PS/2 clock to read scancodes asynchronously.
 *
 * The PS/2 protocol is synchronous serial:
 *  - 1 start bit (0)
 *  - 8 data bits (LSB first)
 *  - 1 parity bit (odd)
 *  - 1 stop bit (1)
 * Sampling on the falling edge of the clock.
 */

#ifndef PS2KEYBOARD_H
#define PS2KEYBOARD_H

#include <Arduino.h>
#include "hardware/gpio.h"

// Scancode buffer size
#define PS2_BUFFER_SIZE 32

class PS2Keyboard {
public:
    PS2Keyboard(uint8_t dataPin, uint8_t clockPin);

    void    begin();
    bool    available();          // True if a byte is in the buffer
    uint8_t read();               // Read the next byte (raw scancode)

    // Scancode set 2 → key released (preceded by 0xF0)
    // Scancode with extension (preceded by 0xE0)

private:
    uint8_t  _dataPin;
    uint8_t  _clockPin;

    // Circular buffer (accessed by ISR)
    volatile uint8_t  _buffer[PS2_BUFFER_SIZE];
    volatile uint8_t  _head;
    volatile uint8_t  _tail;

    // PS/2 serial state machine
    volatile uint8_t  _bitCount;
    volatile uint8_t  _shiftReg;
    volatile uint8_t  _parity;

    // Static ISR (singleton pattern for GPIO interrupt)
    static PS2Keyboard* _instance;
    static void gpioISR(uint gpio, uint32_t events);

    void handleBit();
};

#endif // PS2KEYBOARD_H
