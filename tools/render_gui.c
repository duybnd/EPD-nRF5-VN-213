// Host-side renderer for the GUI code: draws one frame into a BMP file, so
// layouts can be checked without flashing a device (works on any OS).
//
//   cc -IGUI -D__HEAP_SIZE=8192 -o render_gui tools/render_gui.c GUI/*.c
//   ./render_gui out.bmp --mode calendar --lang vi --time "2026-12-12 10:53"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "GUI.h"

static uint8_t* fb;  // 0 white, 1 black, 2 red; native panel orientation
static uint16_t fb_w, fb_h;

static void store(void* user_data, uint8_t* black, uint8_t* color, uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    uint16_t wb = (w + 7) / 8;
    for (uint16_t j = 0; j < h; j++) {
        for (uint16_t i = 0; i < w; i++) {
            uint8_t mask = 0x80 >> (i & 7);
            uint8_t v = 0;
            if (color && !(color[i / 8 + j * wb] & mask)) v = 2;
            if (!(black[i / 8 + j * wb] & mask)) v = 1;
            if (x + i < fb_w && y + j < fb_h) fb[(y + j) * fb_w + x + i] = v;
        }
    }
}

static void put32(FILE* f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void put16(FILE* f, uint16_t v) { fwrite(&v, 2, 1, f); }

// rot: quarter turns applied to the native frame so it is saved the way it is viewed
static void write_bmp(const char* path, int rot, int scale) {
    int w = (rot & 1) ? fb_h : fb_w, h = (rot & 1) ? fb_w : fb_h;
    int W = w * scale, H = h * scale, stride = (W * 3 + 3) & ~3;
    FILE* f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fputc('B', f); fputc('M', f);
    put32(f, 54 + stride * H); put32(f, 0); put32(f, 54);
    put32(f, 40); put32(f, W); put32(f, H); put16(f, 1); put16(f, 24);
    put32(f, 0); put32(f, stride * H); put32(f, 2835); put32(f, 2835); put32(f, 0); put32(f, 0);
    static const uint8_t bgr[3][3] = {{0xE6, 0xE6, 0xE6}, {0x20, 0x20, 0x20}, {0x30, 0x20, 0xB0}};
    uint8_t* row = calloc(1, stride);
    for (int Y = H - 1; Y >= 0; Y--) {
        for (int X = 0; X < W; X++) {
            int x = X / scale, y = Y / scale, nx, ny;
            switch (rot & 3) {
                case 1: nx = fb_w - 1 - y; ny = x; break;
                case 2: nx = fb_w - 1 - x; ny = fb_h - 1 - y; break;
                case 3: nx = y; ny = fb_h - 1 - x; break;
                default: nx = x; ny = y; break;
            }
            memcpy(&row[X * 3], bgr[fb[ny * fb_w + nx]], 3);
        }
        fwrite(row, 1, stride, f);
    }
    free(row);
    fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr,
                "usage: %s out.bmp [--mode calendar|clock|random] [--seed N] [--temp C] [--lang vi|en|zh] [--no-lunar] [--flip]\n"
                "       [--week-start 0-6] [--time \"YYYY-MM-DD HH:MM\"] [--voltage mV] [--name NAME]\n"
                "       [--size WxH] [--scale N] [--bw]\n",
                argv[0]);
        return 1;
    }
    gui_data_t data = {.mode = MODE_CALENDAR, .color = 2, .width = 128, .height = 250, .voltage = 3000,
                       .temperature = 25, .lang = GUI_LANG_VI, .lunar = true};
    strcpy(data.ssid, "NRF_EPD_2CD5");
    int scale = 3, seed = 1, card = -1, d0 = 0, d1 = 0;
    struct tm tm = {.tm_year = 126, .tm_mon = 11, .tm_mday = 12, .tm_hour = 10, .tm_min = 53};
    for (int i = 2; i < argc; i++) {
        const char* a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--mode")) { data.mode = !strcmp(v, "clock") ? MODE_CLOCK : !strcmp(v, "random") ? MODE_RANDOM : MODE_CALENDAR; i++; }
        else if (!strcmp(a, "--seed")) { seed = atoi(v); i++; }
        else if (!strcmp(a, "--card")) { int c0, c1; if (sscanf(v, "%d,%d", &c0, &c1) == 2) card = c0 + 100 * c1; i++; }
        else if (!strcmp(a, "--dice")) { sscanf(v, "%d,%d", &d0, &d1); i++; }
        else if (!strcmp(a, "--temp")) { data.temperature = atoi(v); i++; }
        else if (!strcmp(a, "--lang")) { data.lang = !strcmp(v, "en") ? GUI_LANG_EN : !strcmp(v, "zh") ? GUI_LANG_ZH : GUI_LANG_VI; i++; }
        else if (!strcmp(a, "--no-lunar")) data.lunar = false;
        else if (!strcmp(a, "--flip")) data.flip = true;
        else if (!strcmp(a, "--bw")) data.color = 1;
        else if (!strcmp(a, "--week-start")) { data.week_start = atoi(v); i++; }
        else if (!strcmp(a, "--voltage")) { data.voltage = atoi(v); i++; }
        else if (!strcmp(a, "--scale")) { scale = atoi(v); i++; }
        else if (!strcmp(a, "--name")) { snprintf(data.ssid, sizeof(data.ssid), "%s", v); i++; }
        else if (!strcmp(a, "--size")) { int w, h; if (sscanf(v, "%dx%d", &w, &h) == 2) { data.width = w; data.height = h; } i++; }
        else if (!strcmp(a, "--time")) {
            sscanf(v, "%d-%d-%d %d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min);
            tm.tm_year -= 1900; tm.tm_mon -= 1; i++;
        } else { fprintf(stderr, "unknown option %s\n", a); return 1; }
    }
    data.timestamp = (uint32_t)timegm(&tm);  // the firmware keeps local time in its timestamp

    srand(seed);
    data.dice[0] = rand() % 6 + 1; data.dice[1] = rand() % 6 + 1; data.cards[0] = rand() % 52; data.cards[1] = (data.cards[0] + 1 + rand() % 51) % 52;
    for (int k = 0; k < 6; k++) data.numbers[k] = rand() % 100;
    if (card >= 0) { data.cards[0] = card % 100; data.cards[1] = card / 100; }
    if (d0) { data.dice[0] = d0; data.dice[1] = d1; }

    fb_w = data.width; fb_h = data.height;
    fb = calloc(fb_w, fb_h);
    DrawGUI(&data, store, NULL);

    // Save the small panel the way it is held: portrait clock, landscape calendar.
    int rot = 0;
    if (data.width == 128 && data.height == 250) {
        if (data.mode == MODE_CALENDAR || data.mode == MODE_RANDOM) rot = data.flip ? 1 : 3;
        else rot = data.flip ? 2 : 0;
    }
    write_bmp(argv[1], rot, scale < 1 ? 1 : scale);
    return 0;
}
