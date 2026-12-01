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

// ============================================================
//  HARDWARE CONFIGURATION
// ============================================================

// Select Display TFT via TFT_eSPI  or  HDMI display via PicoDVI
//#define USE_DVI_DISPLAY

#ifdef USE_DVI_DISPLAY

// ---- DVI display via PicoDVI
#define SCREEN_WIDTH   640
#define SCREEN_HEIGHT  240  // Vertical pixel doubling

// The usable CPC video area is 640x200 (mode 0/1/2), centered vertically.
#define CPC_SCREEN_W   640
#define CPC_SCREEN_H   200
#define CPC_SCREEN_Y_OFFSET  ((TFT_HEIGHT - CPC_SCREEN_H) / 2)

#else

// ---- ILI9341 display via TFT_eSPI (pins defined in TFT_eSPI's User_Setup.h) ----
#define SCREEN_WIDTH  320
#define SCREEN_HEIGHT 240

// The usable CPC video area is 320x200 (mode 0/1), centered vertically.
#define CPC_SCREEN_W   320
#define CPC_SCREEN_H   200
#define CPC_SCREEN_Y_OFFSET  ((TFT_HEIGHT - CPC_SCREEN_H) / 2)

#endif

// overclock
#define PICO_CLOCK_KHZ 276000
// ---- PS/2 ----
#define PS2_DATA_PIN   27
#define PS2_CLK_PIN    28

// SD CARD
#define SD_CS_PIN   22  // was 13
#define SD_SCLK_PIN  5  // was 10
#define SD_MOSI_PIN 11
#define SD_MISO_PIN 12

// ---- 5-way digital joystick + buttons ----
#define JOY_UP_PIN      2
#define JOY_DOWN_PIN    3
#define JOY_LEFT_PIN    4
#define JOY_RIGHT_PIN   5
#define JOY_FIRE1_PIN   6
#define JOY_FIRE2_PIN  26

// ---- CPU CPC464 ----
#define CPC_CPU_HZ     4000000UL

#define USE_FDC_AMSDOS 1   // <-- CHANGE HERE: 1 = real FDC+AMSDOS, 0 = fast HLE trap

// CRTC HSYNC frequency (~15625Hz), one frame lasts 1/50s.
// For simplicity, use a T-state counter to generate Gate Array
// interrupt pulses (every 52 lines -> 6 times/frame).
#define TSTATES_PER_FRAME   (CPC_CPU_HZ / 50)   // 80000 T-state per frame (PAL 50Hz)
#define TSTATES_PER_HSYNC   64                  // about 15625Hz -> 4MHz/15625 = 256... see gatearray.h
