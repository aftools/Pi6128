/*
 * Questo file fa parte del progetto Pi464.
 *
 * Copyright (C) 2026 Ivan Vettori
 *
 * Questo file è opera originale dell'autore e viene rilasciato
 * sotto licenza GNU General Public License v3.0.
 * Puoi ridistribuirlo e/o modificarlo secondo i termini della GPLv3.
 *
 * Questo programma è distribuito nella speranza che sia utile,
 * ma SENZA ALCUNA GARANZIA; senza neppure la garanzia implicita
 * di COMMERCIABILITÀ o IDONEITÀ PER UN PARTICOLARE SCOPO.
 * Vedi la licenza GPLv3 per maggiori dettagli.
 * 
 *  ============================================================
 *  Emulatore Amstrad CPC464 per Raspberry Pi Pico
 *   - CPU: Z80 di PiMSX (github.com/ivanvddr/PiMSX), PATCHATA per
 *    usare porte I/O a 16 bit (vedi Z80.h/Z80.cpp, cerca "MODIFICA CPC")
 *  - Video: ILI9341 320x240 via TFT_eSPI + DMA (core1)
 *  - Audio: AY3891 Usa PWM su GPIO15 con IRQ diretta. 
 *     IRQ PWM_IRQ_WRAP viene abilitata su core0 (via
 *    ay.begin() chiamata in setup), core0 rialimenta anche il ring
 *    buffer chiamando ay.update() nel loop - stessa architettura
 *     "generazione su core0 / interrupt servita su core0"
 *   - Tastiera: PS/2 (classe PS2Keyboard)
 *   - Joystick: 5 vie + 2 pulsanti passivi
 *  - Disco: due metodi disponibili, selezionabili con USE_FDC_AMSDOS:
 *       0 = Trap HLE veloce (bypassa CAS_IN_*, niente FDC/AMSDOS reali)
 *       1 = FDC reale (uPD765) + ROM AMSDOS vera (richiede amsdosrom.h)
 *    I due metodi NON possono essere attivi contemporaneamente: il
 *    codice di entrambi resta nello sketch, ma solo uno e' agganciato
 *    a ioRead()/ioWrite()/loop() a seconda dello switch.					 
 *  ============================================================
 */
 /* 
 * translated to English:
 * =============================================================
 * This file is part of the Pi464 project. 
 *
 * Copyright (C) 2026 Ivan Vettori
 *
 * This file is the author's original work and is released
 * under the GNU General Public License v3.0. 
 * You may redistribute and/or modify it under the terms of the GPLv3. 
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. 
 * See the GPLv3 license for more details. 
 *
 *  ============================================================
 *  Amstrad CPC464 emulator for Raspberry Pi Pico
 *  - CPU: Z80 from PiMSX (github.com/ivanvddr/PiMSX), PATCHED to
 *    use 16-bit I/O ports (see Z80.h/Z80.cpp, search for "CPC MODIFICATION")
 *  - Video: ILI9341 320x240 via TFT_eSPI + DMA (core1)
 *  - Audio: AY3891 Uses PWM on GPIO15 with direct IRQ. 
 *     The PWM_IRQ_WRAP IRQ is enabled on core0 (via
 *     ay.begin() called in setup); core0 also replenishes the ring
 *     buffer by calling ay.update() in the loop — following the same
 *     "generation on core0 / interrupt serviced on core0" architecture.
 *  - Keyboard: PS/2 (PS2Keyboard class)
 *  - Joystick: 5-way + 2 passive buttons
 *  - Disk: two methods available, selectable via USE_FDC_AMSDOS:
 *       0 = Fast HLE trap (bypasses CAS_IN_*, no real FDC/AMSDOS)
 *       1 = Real FDC (uPD765) + genuine AMSDOS ROM (requires amsdosrom.h)
 *    The two methods CANNOT be active simultaneously: the
 *    code for both remains in the sketch, but only one is hooked
 *    into ioRead()/ioWrite()/loop() depending on the switch setting.
 *  ============================================================
 */
/*
 * Adapted to emulate the Amstrad CPC 6128
 */
 
#include <TFT_eSPI.h>
#include "config.h"
#include "src/memory.h"
#include "src/gatearray.h"
#include "src/ppi8255.h"
#include "src/video.h"
#include "src/AY3891.h"
#include "src/keyboard_ps2.h"
#include "src/joystick.h"
#include "src/Z80.h"
#include "src/perf.h"
#include "src/PS2Keyboard.h"
#include "src/CPCLogo.h"
#include "src/CPCMenu.h"
#include "src/CPCGameBrowser.h"
#include "src/timing.h"
#include "src/storage.h"
// ---- Fast HLE trap method (no real FDC/AMSDOS) ----
// ---- Trap HLE method (fast, no real FDC/AMSDOS)        ----
#include "src/dsk.h"
#include "src/hle_cas.h"
#include "src/autorun.h"
// ---- Real FDC method + AMSDOS ----
// ---- Real FDC method + AMSDOS  ----
#include "src/dsk_sectors.h"
#include "src/fdc.h"
// overclock
#include "hardware/vreg.h"    // For vreg_set_voltage
#include "hardware/clocks.h"  // For clock_configure and clk_peri

enum AppState {
    STATE_MENU,
    STATE_BASIC,
    STATE_GAME
};

AppState currentState = STATE_MENU;

CPCMenu* menu = nullptr;
CPCGameBrowser* gameBrowser = nullptr;

PerfStats perf;

Z80 z80;
TFT_eSPI tft = TFT_eSPI();
PS2Keyboard ps2Kbd(PS2_DATA_PIN, PS2_CLK_PIN);
AY3891 ay;

// Disk for the real FDC method (the HLE one, "currentDsk", is
// already declared extern in dsk.h and defined in dsk.cpp).
// Disk for the real FDC method (the one for HLE, "currentDsk", is
// already declared extern in dsk.h and defined in dsk.cpp)
DskImage2 gameDisk;																	  
static uint32_t tstateAccum = 0;
volatile bool firmwareReady = false;   // also accessible from video.h
volatile bool sysClocksReady = false;  // ensures tft.init runs only after SPI bus overclocking

// CPC keyboard matrix: 10 rows x 8 bits (active low = key pressed).
//  Actual definition (see keyboard_matrix.h for the extern declaration
//  shared with keyboard_ps2.h, joystick.h, and AY3891.cpp).
// CPC keyboard matrix: 10 rows x 8 bits (active low = key pressed).
//  Actual definition (see keyboard_matrix.h for the extern declaration
//  shared with keyboard_ps2.h, joystick.h, and AY3891.cpp).
volatile uint8_t keyMatrix[10] = {0xFF,0xFF,0xFF,0xFF,0xFF,
                                   0xFF,0xFF,0xFF,0xFF,0xFF};	
volatile uint8_t cpcKeyboardRowSel = 0;
volatile uint8_t kbdRow6Mask = 0xFF;
volatile uint8_t joyRow6Mask = 0xFF;	


void cleanupTFT() {
    Serial.println("Cleanup TFT...");
    
    tft.endWrite();
    
    uint32_t timeout = millis();
    while (tft.dmaBusy() && (millis() - timeout < 200)) {
        delay(1);
    }
    
    if (tft.dmaBusy()) {
        Serial.println("TFT DMA force stop!");
        // TFT_eSPI uses channels 0 and 1 by default.
        dma_channel_abort(0);
        dma_channel_abort(1);
    }
    
    tft.fillScreen(TFT_BLACK);
    delay(50); // wait for fillScreen to finish
    
    tft.setViewport(0, 0, 320, 240);
    tft.setTextDatum(TL_DATUM);
    
    Serial.println("TFT clean");
}

void resetAllDMA() {
    Serial.println("Reset DMA channels...");
    
    // Stop all active DMA transactions.
    for (int ch = 0; ch < 12; ch++) {
        dma_channel_abort(ch);
        dma_channel_wait_for_finish_blocking(ch);
        
        // Release it if it was claimed.
        if (dma_channel_is_claimed(ch)) {
            dma_channel_unclaim(ch);
        }
    }
    
    // Reset the DMA controller hardware.
    hw_clear_bits(&dma_hw->ch[0].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    
    delay(10);
    Serial.println("DMA reset complete");
}
															 
// ---- CPC464 I/O address decoding -----------------------------------
// Address-bus bits 15,14 select the device (classic CPC scheme):
//   01 -> Gate Array   (0x4000-0x7FFF, write)
//   10 -> CRTC 6845    (0x8000-0xBFFF)
//   11 -> PPI 8255     (0xC000-0xFFFF)
//
// FDC ports (&FB7E/&FB7F) and upper ROM selection (&DFxx) are
// handled EXPLICITLY before the raw hi/sel switch; otherwise the 2-bit
// decoding below would route them incorrectly (e.g. &DFxx has hi=3 and
// could be mistaken for the PPI).
// They are always active, regardless of USE_FDC_AMSDOS: in
// Trap HLE mode they are simply never accessed by the
// firmware (CAS_IN_* calls are intercepted well before reaching here),
// so they do not interfere.
uint8_t ioRead(uint16_t port) {
    // ---- FDC: Main Status Register (&FB7E) ----
    if (port == 0xFB7E) {
        return fdc.readMSR();
    }
    // ---- FDC: data register (&FB7F) ----
    if (port == 0xFB7F) {
        return fdc.readData();
    }						 
    uint8_t hi = (port >> 14) & 0x03;
    uint8_t sel = (port >> 8) & 0x03;
    switch (hi) {
        case 2: // CRTC
            if (sel == 3) return crtcReadData();
            return 0xFF;
        case 3: // PPI
            switch (sel) {
                case 0: return ppiReadPortA();
                case 1: return ppiReadPortB();
                case 2: return ppiReadPortC();
                default: return 0xFF;
            }
        default:
            return 0xFF;
    }
}

void ioWrite(uint16_t port, uint8_t val) {
    // ---- Upper ROM selection (official &DFxx port, bit13=0) ----
    if ((port & 0x2000) == 0) {
        romSelectWrite(val);
        return;
    }
    // ---- FDC: motor control (&FA7E), ignored: no real drive motion needed ----
    if (port == 0xFA7E) {
        return;
    }
    // ---- FDC: data register (&FB7F) ----
    if (port == 0xFB7F) {
        fdc.writeData(val);
        return;
    }																				
    uint8_t hi  = (port >> 14) & 0x03;
    uint8_t sel = (port >> 8) & 0x03;
    switch (hi) {
        case 1: // Gate Array
            gateArrayWrite(val);
            break;
        case 2: // CRTC
            if (sel == 0) crtcSelectReg(val);
            else if (sel == 1) crtcWriteData(val);
            break;
        case 3: // PPI
            switch (sel) {
                case 0: ppiWritePortA(val); break;
                case 1: ppiWritePortB(val); break;   // now handled!
                case 2: ppiWritePortC(val); break;
                case 3: ppiWriteControl(val); break;
            }
            break;
        default:
            break;
    }
}


// Execute 'steps' Z80 instructions, handling the CRTC and interrupts.
void runCpuSteps(uint32_t steps) {
    for (uint32_t i = 0; i < steps; i++) {
        int cycles = z80.step();
        tstateAccum += cycles;
        while (tstateAccum >= 256) {
            tstateAccum -= 256;
            crtcTickScanline();
        }
        if (gaIntPending) {
            gaIntPending = false;
            z80.triggerINT();
        }
    }
}

void setup() {
    Serial.begin(115200);

    //overclock
    vreg_set_voltage(VREG_VOLTAGE_1_20);
    set_sys_clock_khz(PICO_CLOCK_KHZ, true);
    clock_configure(
      clk_peri,
    0, // No glitchless mux
      CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, // Source: System PLL
      PICO_CLOCK_KHZ * 1000, // Input frequency (276 MHz)
      PICO_CLOCK_KHZ * 1000  // Requested output frequency (276 MHz)
    );		

    tft.init();
    tft.initDMA();
    tft.setRotation(1); // 320x240
    tft.setSwapBytes(true);

    tft.fillScreen(TFT_BLACK);
    // test:
    tft.fillScreen(TFT_RED);

    joystickInit();

    menu = new CPCMenu(&tft);
    
    // Set the logo.
    menu->setLogo(logoPiCPC, 143, 70);
    
    // Initialize menu.
    menu->begin();
    
    Serial.println("Setup completed!");
}

void handleMenu() {
    MenuAction action = menu->update(); 
    
    switch (action) {
        case ACTION_START_BASIC:
            Serial.println("BASIC start...");
            currentState = STATE_BASIC;
            break;
            
        case ACTION_START_GAME:
            Serial.println("GAME menu start...");
            currentState = STATE_GAME;
            break;

        case ACTION_NONE:
        default:
            // No action
            break;
    }
}

void handleBasic() {
  SPI1.end();
  delay(100);
  resetAllDMA();
  cleanupTFT();
  delay(100);
  CPCsetup();
  CPCloop();
}

void handleGameBrowser() {
    // Create browser only once.
    if (!gameBrowser) {
        
        // Create the browser (pass the filesystem from the loader).
        gameBrowser = new CPCGameBrowser(&tft);
        gameBrowser->setLogo(logoPiCPC_small, 61, 30);
        gameBrowser->setPath("/disks");
        gameBrowser->setFileExt(".dsk");
        
        if (!gameBrowser->begin()) {
            Serial.println("Browser init failed!");
            delete gameBrowser;
            gameBrowser = nullptr;
            currentState = STATE_MENU;
            menu->draw();
            return;
        }
        
        // Browser OK, release menu.
        delete menu;
        menu = nullptr;
        Serial.printf("Browser active (%s)\n", storageName() );
    }
    
    uint8_t joyState = joystickReadHardware();
    // Update the browser.
    bool gameSelected = gameBrowser->update(joyState);
    
    if (gameSelected) {
        Serial.println("Disk selected!");
        
        // Retrieve the path from the browser.
        String diskPath = gameBrowser->getDiskSelected();
        
        // ========================================
        // STEP 1: Release browser.
        // ========================================
        delete gameBrowser;
        gameBrowser = nullptr;
        Serial.println("Browser destroyed");
        
        
        // ========================================
        // STEP 3: Reset hardware
        // ========================================
        resetAllDMA();
        cleanupTFT();
        delay(100);
        
        // ========================================
        // STEP 4: Setup CPC
        // ========================================
        CPCsetup();
        
        // ========================================
        // STEP 5: Load the game with the loader!
        // ========================================
        loadDisk(diskPath.c_str());
        
        Serial.println("disk loaded!");
        
        CPCloop();
    }
    
    delay(10);
    yield();
}

void loop() {
      switch (currentState) {
        case STATE_MENU:
            handleMenu();
            break;
            
        case STATE_BASIC:
            handleBasic();
            break;
            
        case STATE_GAME:
            handleGameBrowser();
            break;
      } 
}

void loadDisk(const char* dsk) {
    // ---- Disk mount and autorun ----
    // Done AFTER warm-up: the disk is "inserted" after firmware startup,
    // exactly like inserting a floppy into an already-running CPC.
    Serial.printf("[Main] Storage attivo: %s\n", storageName());

    #if USE_FDC_AMSDOS
            // ---- Real FDC + AMSDOS method ----
            if (gameDisk.mount(dsk)) {
                fdc.insertDisk(&gameDisk);
                Serial.println("[Main] Disco inserito nell'FDC. Dal BASIC: RUN\"nomefile o "
                                "comandi |disco, a seconda di come il firmware seleziona AMSDOS.");
            } else {
                Serial.printf("[Main] Impossibile montare %s\n", dsk);
            }
    #else
            // ---- Fast HLE trap method ----
            if (currentDsk.mount(dsk)) {
                if (!autorunBoot(z80)) {
                    Serial.println("[Main] Autorun non riuscito: il disco resta montato; "
                                    "l'HLE gestira' comunque un RUN\"nomefile digitato a mano");
                }
            } else {
                Serial.printf("[Main] Impossibile montare %s, si parte dal prompt BASIC\n", DSK_FILE_PATH);
            }
    #endif
}

void CPCsetup() {

    //sync start core1 work
    sysClocksReady = true;

    memoryInit();
    crtcInit();            // initial CRTC state (default registers, MA, counters)
    keyboardInit();

    z80.begin(memRead, memWrite, ioRead, ioWrite);
    z80.reset();
    z80.setPC(0x0000);          // CPC firmware starts at 0x0000 (lower ROM)
    z80.setInterruptMode(1);    // CPC always runs in IM1 (RST 0x38 on INT)

    // --- Warm up the firmware ---
    // The CPC464 firmware takes about 100,000 instructions to reach the BASIC prompt.
    // Use 1,000,000 to be safe.
    runCpuSteps(1000000);
    firmwareReady = true;   // rendering can now start
    ay.begin();
    timingInit(); 

}

void CPCloop() {

      while(true) {
          
          int cycles;			

          #if USE_FDC_AMSDOS
            // ---- Real FDC method: no interception; firmware/AMSDOS
            //      communicates with the FDC through normal I/O ports ----
            //uint32_t t0 = micros();
            cycles = z80.step();
            //perf.cpuBusyUs += micros() - t0;
          #else
            // ---- Fast HLE trap method ----
            if (hleCasIntercept(z80)) {
              // The instruction at this address (CALL to a firmware
              // CAS_IN_* routine) was handled directly by our C++ logic
              // instead of the actual Z80/ROM code: still charge a plausible
              // number of T-states to avoid significantly altering CRTC/interrupt
              // timing (a real CALL+RET would cost about 10-40 T-states;
              // the exact value is not critical here).
              cycles = 40;
            } else {
              cycles = z80.step();    // execute one instruction and return the T-states used
            }
          #endif

          tstateAccum += (uint32_t)cycles;	

          //uint32_t t0 = micros(); 
          //int cycles = z80.step();    // execute one instruction and return the T-states used
          //tstateAccum += (uint32_t)cycles;
          //perf.cpuBusyUs += micros() - t0;

          // The CPC CRTC runs at 1 MHz (4x slower than the CPU): one
          // scanline lasts 64 us = 64 CRTC ticks = 256 Z80 T-states at 4 MHz.
          // Advance the CRTC state machine (vertical timing, interrupts,
          // video addressing) one scanline at a time.
          while (tstateAccum >= 256) {
              tstateAccum -= 256;
              crtcTickScanline();
              timingThrottleScanline();
          }

          if (gaIntPending) {
              gaIntPending = false;
              z80.triggerINT();   // in IM1 the vector is ignored (always jumps to 0x0038)
          }

          keyboardTask();
          joystickTask();
          //uint32_t ta = micros();    
          ay.update();
          //perf.audioBusyUs += micros() - ta;

          //perfMaybeReport(); 
      } 
}

// ============================================================
//  CORE 1: display update (DMA)
// ============================================================
void setup1() {
    //wait for sys overclock
    while (!sysClocksReady) {
        tight_loop_contents();   // lightweight busy-wait
    }
    videoInit();
	  //ay.begin();
}

void loop1() {
    renderFrame();
}
