#ifndef __GUI_H
#define __GUI_H

#include <stdbool.h>

#include "Adafruit_GFX.h"

typedef enum {
    MODE_PICTURE = 0,
    MODE_CALENDAR = 1,
    MODE_CLOCK = 2,       // clock face, 24-hour
    MODE_RANDOM = 3,      // dice, a playing card and six numbers (128x250 panels)
    MODE_CLOCK_12H = 4,   // clock face, 12-hour with AM/PM (copy of MODE_CLOCK)
    MODE_CALENDAR_LUNAR = 5, // calendar mode with lunar dates (copy of MODE_CALENDAR, shows lunar info)
    MODE_CUSTOM = 6,      // clock face defined by a JSON layout file
} display_mode_t;

typedef enum {
    GUI_LANG_VI = 0,
    GUI_LANG_EN = 1,
    GUI_LANG_ZH = 2,
} gui_lang_t;

typedef struct {
    display_mode_t mode;
    uint16_t color;
    uint16_t width;
    uint16_t height;
    uint32_t timestamp;
    uint8_t week_start;  // 0: Sunday, 1: Monday
    int8_t temperature;
    uint16_t voltage;
    char ssid[20];
    // Options of the small-panel (128x250) layouts
    gui_lang_t lang;
    bool lunar;  // show lunar calendar info
    bool flip;   // rotate by 180 degrees
    // Random mode: drawn by the caller, so that every page of a frame shows the same values
    uint8_t dice[2];     // 1-6
    uint8_t cards[2];    // two different cards 0-51: rank card % 13 (0 ace .. 12 king), suit card / 13 (spades, hearts, diamonds, clubs)
    uint8_t numbers[6];  // 0-99
} gui_data_t;

void DrawGUI(gui_data_t* data, buffer_callback callback, void* callback_data);

#endif
