#include "GUI.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "Lunar.h"
#include "fonts.h"

#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))
#define GFX_printf_styled(gfx, fg, bg, font, ...) \
    GFX_setTextColor(gfx, fg, bg);                \
    GFX_setFont(gfx, font);                       \
    GFX_printf(gfx, __VA_ARGS__);

// height to use larger layout
#define large_layout(data) ((data)->height >= 400)

typedef struct {
    uint8_t month;
    uint8_t day;
    char name[10];  // 3x3+1
} Festival;

static const Festival festivals[] = {
    {1, 1, "元旦节"},  {2, 14, "情人节"}, {3, 8, "妇女节"},  {3, 12, "植树节"},  {4, 1, "愚人节"},
    {5, 1, "劳动节"},  {5, 4, "青年节"},  {6, 1, "儿童节"},  {7, 1, "建党节"},   {8, 1, "建军节"},
    {9, 10, "教师节"}, {10, 1, "国庆节"}, {11, 1, "万圣节"}, {12, 24, "平安夜"}, {12, 25, "圣诞节"},
};

static const Festival festivals_lunar[] = {
    {1, 1, "春节"},    {1, 15, "元宵节"}, {2, 2, "龙抬头"},  {5, 5, "端午节"},  {7, 7, "七夕节"}, {7, 15, "中元节"},
    {8, 15, "中秋节"}, {9, 9, "重阳节"},  {10, 1, "寒衣节"}, {12, 8, "腊八节"}, {12, 30, "除夕"},
};

// 放假和调休数据，每年更新
#define HOLIDAY_YEAR 2026
static const uint16_t holidays[] = {
    0x0101, 0x0102, 0x0103, 0x1104, 0x120E, 0x020F, 0x0210, 0x0211, 0x0212, 0x0213, 0x0214, 0x0215, 0x0216,
    0x0217, 0x121C, 0x0404, 0x0405, 0x0406, 0x0501, 0x0502, 0x0503, 0x0504, 0x0505, 0x1509, 0x0613, 0x0614,
    0x0615, 0x0919, 0x091A, 0x091B, 0x1914, 0x0A01, 0x0A02, 0x0A03, 0x0A04, 0x0A05, 0x0A06, 0x0A07, 0x1A0A,
};

static bool GetHoliday(uint8_t mon, uint8_t day, bool* work) {
    for (uint8_t i = 0; i < ARRAY_SIZE(holidays); i++) {
        if (((holidays[i] >> 8) & 0xF) == mon && (holidays[i] & 0xFF) == day) {
            *work = ((holidays[i] >> 12) & 0xF) > 0;
            return true;
        }
    }
    return false;
}

static bool GetFestival(uint16_t year, uint8_t mon, uint8_t day, uint8_t week, struct Lunar_Date* Lunar,
                        char* festival) {
    // 农历节日
    for (uint8_t i = 0; i < ARRAY_SIZE(festivals_lunar); i++) {
        if (Lunar->Month == festivals_lunar[i].month && Lunar->Date == festivals_lunar[i].day) {
            strcpy(festival, festivals_lunar[i].name);
            return true;
        }
    }

    // 除夕：春节前一天（12/29 或 12/30），12/30 已在上面判断
    if (Lunar->Month == 12 && Lunar->Date == 29) {
        struct Lunar_Date nextLunar;
        struct devtm tm = {year, mon, day, 0, 0, 0, week};
        transformTime(transformTimeStruct(&tm) + 86400, &tm);
        LUNAR_SolarToLunar(&nextLunar, tm.tm_year + YEAR0, tm.tm_mon + 1, tm.tm_mday);
        if (nextLunar.Month == 1 && nextLunar.Date == 1) {
            strcpy(festival, "除夕");
            return true;
        }
    }
    // 母亲节: 五月第二个星期日
    if (mon == 5 && week == 0 && day >= 8 && day <= 14) {
        strcpy(festival, "母亲节");
        return true;
    }
    // 父亲节: 六月第三个星期日
    if (mon == 6 && week == 0 && day >= 15 && day <= 21) {
        strcpy(festival, "父亲节");
        return true;
    }
    // 感恩节：十一月第四个星期四
    if (mon == 11 && week == 4 && day >= 22 && day <= 28) {
        strcpy(festival, "感恩节");
        return true;
    }

    // 公历节日
    for (uint8_t i = 0; i < ARRAY_SIZE(festivals); i++) {
        if (mon == festivals[i].month && day == festivals[i].day) {
            strcpy(festival, festivals[i].name);
            return true;
        }
    }

    // 二十四节气
    uint8_t JQdate;
    if (GetJieQi(year, mon, day, &JQdate) && JQdate == day) {
        uint8_t JQ = (mon - 1) * 2;
        if (day >= 15) JQ++;
        strcpy(festival, JieQiStr[JQ]);
        if (JQ == 6)  // 清明
            strcat(festival, "节");

        return true;
    }

    return false;
}

static void DrawTimeSyncTip(Adafruit_GFX* gfx, gui_data_t* data) {
    const char* title = "SYNC TIME!";
    const char* url = "https://tsl0922.github.io/EPD-nRF5";

    GFX_setFont(gfx, u8g2_font_wqy9_t_lunar);

    int16_t fh = GFX_getFontHeight(gfx);
    int16_t box_w = GFX_getUTF8Width(gfx, url) + 20;
    int16_t box_h = fh * 2 + 20;
    int16_t box_x = (data->width - box_w) / 2;
    int16_t box_y = data->height / 2 - box_h / 2;

    GFX_fillRect(gfx, box_x, box_y, box_w, box_h, GFX_WHITE);
    GFX_drawRoundRect(gfx, box_x, box_y, box_w, box_h, 5, GFX_BLACK);
    GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
    GFX_setCursor(gfx, box_x + (box_w - GFX_getUTF8Width(gfx, title)) / 2, box_y + 5 + fh);
    GFX_printf(gfx, title);
    GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
    GFX_setCursor(gfx, box_x + 10, box_y + box_h - GFX_getFontAscent(gfx));
    GFX_printf(gfx, url);
}

static uint8_t batt_cal(uint16_t voltage) {
    uint16_t adc_sample = (voltage * 2047) / 3600;
    if (adc_sample > 1705)
        return 100;
    else if (adc_sample <= 1705 && adc_sample > 1584)
        return 28 + (uint8_t)(((((adc_sample - 1584) << 16) / (1705 - 1584)) * 72) >> 16);
    else if (adc_sample <= 1584 && adc_sample > 1360)
        return 4 + (uint8_t)(((((adc_sample - 1360) << 16) / (1584 - 1360)) * 24) >> 16);
    else if (adc_sample <= 1360 && adc_sample > 1136)
        return (uint8_t)(((((adc_sample - 1136) << 16) / (1360 - 1136)) * 4) >> 16);
    else
        return 0;
}

static void DrawBattery(Adafruit_GFX* gfx, int16_t x, int16_t y, uint8_t iw, uint16_t voltage) {
    x -= iw;
    uint8_t level = batt_cal(voltage);
    GFX_setFont(gfx, u8g2_font_wqy9_t_lunar);
    GFX_setCursor(gfx, x - GFX_getUTF8Width(gfx, "3.2V") - 2, y + 9);
    GFX_printf(gfx, "%d.%dV", voltage / 1000, (voltage % 1000) / 100);
    GFX_fillRect(gfx, x, y, iw, 10, GFX_WHITE);
    GFX_drawRect(gfx, x, y, iw, 10, GFX_BLACK);
    GFX_fillRect(gfx, x + iw, y + 4, 2, 2, GFX_BLACK);
    GFX_fillRect(gfx, x + 2, y + 2, 16 * level / 100, 6, GFX_BLACK);
}

// ISO 8601 week number. `year` counts from YEAR0, `mon` from 0; `wday` 0 is Sunday.
static uint8_t WeeksInYear(uint16_t y) {
    uint8_t p = (y + y / 4 - y / 100 + y / 400) % 7;
    uint16_t z = y - 1;
    uint8_t q = (z + z / 4 - z / 100 + z / 400) % 7;
    return (p == 4 || q == 3) ? 53 : 52;
}

static uint8_t GetWeekOfYear(uint8_t year, uint8_t mon, uint8_t mday, uint8_t wday) {
    static const uint16_t days_before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    uint16_t y = year + YEAR0;
    bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    int16_t yday = days_before[mon] + mday + ((leap && mon > 1) ? 1 : 0);
    int16_t week = (yday - (wday == 0 ? 7 : wday) + 10) / 7;
    if (week < 1) return WeeksInYear(y - 1);
    if (week > WeeksInYear(y)) return 1;
    return week;
}

static void DrawDateHeader(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, struct Lunar_Date* Lunar,
                           gui_data_t* data) {
    GFX_setCursor(gfx, x, y - 2);
    GFX_printf_styled(gfx, GFX_RED, GFX_WHITE, u8g2_font_helvB18_tn, "%d", tm->tm_year + YEAR0);
    GFX_printf_styled(gfx, GFX_BLACK, GFX_WHITE, u8g2_font_wqy12_t_lunar, "年");
    GFX_printf_styled(gfx, GFX_RED, GFX_WHITE, u8g2_font_helvB18_tn, "%d", tm->tm_mon + 1);
    GFX_printf_styled(gfx, GFX_BLACK, GFX_WHITE, u8g2_font_wqy12_t_lunar, "月");

    int16_t tx = gfx->tx;
    int16_t ty = y;

    GFX_setFont(gfx, u8g2_font_wqy9_t_lunar);
    GFX_setCursor(gfx, tx, ty);
    if (Lunar->IsLeap) GFX_printf(gfx, " ");
    GFX_printf(gfx, "%s%s%s", Lunar_MonthLeapString[Lunar->IsLeap], Lunar_MonthString[Lunar->Month],
               Lunar_DateString[Lunar->Date]);
    GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
    GFX_printf(gfx, " [%d周]", GetWeekOfYear(tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_wday));

    GFX_setCursor(gfx, tx, ty - 14);
    GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
    GFX_printf(gfx, " %s%s年", Lunar_StemStrig[LUNAR_GetStem(Lunar)], Lunar_BranchStrig[LUNAR_GetBranch(Lunar)]);
    GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
    GFX_printf(gfx, " [%s]", Lunar_ZodiacString[LUNAR_GetZodiac(Lunar)]);

    GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
    DrawBattery(gfx, data->width - 10 - 2, large_layout(data) ? 16 : 6, 20, data->voltage);
    GFX_setCursor(gfx, data->width - GFX_getUTF8Width(gfx, data->ssid) - 10, y);
    GFX_printf(gfx, "%s", data->ssid);
}

static void DrawWeekHeader(Adafruit_GFX* gfx, int16_t x, int16_t y, gui_data_t* data) {
    GFX_setFont(gfx, large_layout(data) ? u8g2_font_wqy12_t_lunar : u8g2_font_wqy9_t_lunar);
    uint8_t w = (data->width - 2 * x) / 7;
    uint8_t h = large_layout(data) ? 32 : 24;
    uint8_t r = (data->width - 2 * x) % 7;
    uint8_t fh = (h - GFX_getFontHeight(gfx)) / 2 + GFX_getFontAscent(gfx) + 1;
    int16_t cw = GFX_getUTF8Width(gfx, Lunar_DayString[0]);
    for (int i = 0; i < 7; i++) {
        uint8_t day = (data->week_start + i) % 7;
        uint16_t bg = (day == 0 || day == 6) ? GFX_RED : GFX_BLACK;
        GFX_fillRect(gfx, x + i * w, y, i == 6 ? (w + r) : w, h, bg);
        GFX_setTextColor(gfx, GFX_WHITE, bg);
        GFX_setCursor(gfx, x + (w - cw) / 2 + i * w, y + fh);
        GFX_printf(gfx, "%s", Lunar_DayString[day]);
    }
}

static void DrawMonthDays(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, struct Lunar_Date* Lunar,
                          gui_data_t* data) {
    uint8_t firstDayWeek = get_first_day_week(tm->tm_year + YEAR0, tm->tm_mon + 1);
    int8_t adjustedFirstDay = (firstDayWeek - data->week_start + 7) % 7;
    uint8_t monthMaxDays = thisMonthMaxDays(tm->tm_year + YEAR0, tm->tm_mon + 1);
    uint8_t monthDayRows = 1 + (monthMaxDays - (7 - adjustedFirstDay) + 6) / 7;

    int16_t bw = (data->width - x - 10) / 7;
    int16_t bh = (data->height - y - 10) / monthDayRows;
    bool large = large_layout(data);

    if (large) {
        for (uint8_t i = 1; i < monthDayRows; i++)
            GFX_drawDottedLine(gfx, x, y + i * bh, x + 7 * bw - 1, y + i * bh, GFX_BLACK, 1, 5);
        for (uint8_t i = 1; i < 7; i++)
            GFX_drawDottedLine(gfx, x + i * bw, y, x + i * bw, y + monthDayRows * bh - 1, GFX_BLACK, 1, 5);
    }

    for (uint8_t i = 0; i < monthMaxDays; i++) {
        uint16_t year = tm->tm_year + YEAR0;
        uint8_t month = tm->tm_mon + 1;
        uint8_t day = i + 1;

        int16_t actualWeek = (firstDayWeek + i) % 7;
        int16_t displayWeek = (adjustedFirstDay + i) % 7;
        bool weekend = (actualWeek == 0) || (actualWeek == 6);

        LUNAR_SolarToLunar(Lunar, year, month, day);

        int16_t cr = large ? 15 : 11;
        if (monthDayRows > 5) cr -= 1;  // reduce circle height for 6 week rows
        int16_t bx = x + (bw - 2 * cr) / 2 + displayWeek * bw;
        int16_t by = y + (bh - 2 * cr) / 2 + (i + adjustedFirstDay) / 7 * bh + 3;

        if (day == tm->tm_mday) {
            GFX_fillCircle(gfx, bx + cr, by + cr - 3, 2 * cr, GFX_RED);
            GFX_setTextColor(gfx, GFX_WHITE, GFX_RED);
        } else {
            GFX_setTextColor(gfx, weekend ? GFX_RED : GFX_BLACK, GFX_WHITE);
        }

        char buf[10] = {0};
        snprintf(buf, sizeof(buf), "%d", day);
        GFX_setFont(gfx, large ? u8g2_font_helvB18_tn : u8g2_font_helvB14_tn);
        GFX_setCursor(gfx, bx + (2 * cr - GFX_getUTF8Width(gfx, buf)) / 2, by - (cr - GFX_getFontHeight(gfx)) - 1);
        GFX_printf(gfx, "%s", buf);

        GFX_setFont(gfx, large ? u8g2_font_wqy12_t_lunar : u8g2_font_wqy9_t_lunar);
        GFX_setFontMode(gfx, 1);  // transparent
        if (GetFestival(year, month, day, actualWeek, Lunar, buf)) {
            if (day != tm->tm_mday) GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
        } else {
            if (Lunar->Date == 1)
                snprintf(buf, sizeof(buf), "%s%s", Lunar_MonthLeapString[Lunar->IsLeap],
                         Lunar_MonthString[Lunar->Month]);
            else
                snprintf(buf, sizeof(buf), "%s", Lunar_DateString[Lunar->Date]);
        }
        GFX_setCursor(gfx, bx + (2 * cr - GFX_getUTF8Width(gfx, buf)) / 2 + 1,
                      gfx->ty + GFX_getFontHeight(gfx) + (large ? 5 : 3));
        GFX_printf(gfx, "%s", buf);

        bool work = false;
        if (year == HOLIDAY_YEAR && GetHoliday(month, day, &work)) {
            if (day == tm->tm_mday) {
                uint16_t rx = bx + (large ? 36 : 27);
                uint16_t ry = by - 2;
                uint8_t cr = large ? 10 : 8;
                GFX_fillCircle(gfx, rx, ry, cr, GFX_WHITE);
                GFX_drawCircle(gfx, rx, ry, cr, GFX_RED);
            }
            GFX_setFont(gfx, u8g2_font_wqy9_t_lunar);
            GFX_setTextColor(gfx, work ? GFX_BLACK : GFX_RED, GFX_WHITE);
            GFX_setCursor(gfx, bx + (large ? 31 : 22), by + 3);
            GFX_printf(gfx, "%s", work ? "班" : "休");
        }
    }
}

static void DrawCalendar(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    bool large = large_layout(data);
    DrawDateHeader(gfx, 10, large ? 38 : 28, tm, Lunar, data);
    DrawWeekHeader(gfx, 10, large ? 44 : 32, data);
    DrawMonthDays(gfx, 10, large ? 84 : 64, tm, Lunar, data);
}

// clang-format off
/* Routine to Draw Large 7-Segment formated number
   Contributed by William Zaggle.

   int n - The number to be displayed
   int xLoc = The x location of the upper left corner of the number
   int yLoc = The y location of the upper left corner of the number
   int cS = The size of the number. 
   fC is the foreground color of the number
   bC is the background color of the number (prevents having to clear previous space)
   nD is the number of digit spaces to occupy (must include space for minus sign for numbers < 0).

   width: nD*(11*cS+2)-2*cS
   height: 20*cS+4

   https://forum.arduino.cc/t/fast-7-segment-number-display-for-tft/296619/4
*/
static void Draw7Number(Adafruit_GFX *gfx, int16_t n, uint16_t xLoc, uint16_t yLoc, int16_t cS, uint16_t fC, uint16_t bC, int16_t nD) {
    uint16_t num=abs(n),i,t,w,col,h,a,b,j=1,d=0,S2=5*cS,S3=2*cS,S4=7*cS,x1=cS+1,x2=S3+S2+1,y1=yLoc+x1,y3=yLoc+S3+S4+1;
    uint16_t seg[7][3]={{x1,yLoc,1},{x2,y1,0},{x2,y3+x1,0},{x1,(2*y3)-yLoc,1},{0,y3+x1,0},{0,y1,0},{x1,y3,1}};
    uint8_t nums[12]={0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F,0x00,0x40},c=(c=abs(cS))>10?10:(c<1)?1:c,cnt=(cnt=abs(nD))>10?10:(cnt<1)?1:cnt;
    for (xLoc+=cnt*(d=S2+(3*S3)+2);cnt>0;cnt--){
      for (i=(num>9)?num%10:((!cnt)&&(n<0))?11:((nD<0)&&(!num))?10:num,xLoc-=d,num/=10,j=0;j<7;++j){
        col=(nums[i]&(1<<j))?fC:bC;
        if (seg[j][2])for(w=S2,t=seg[j][1]+S3,h=seg[j][1]+cS,a=xLoc+seg[j][0]+cS,b=seg[j][1];b<h;b++,a--,w+=2)GFX_drawFastHLine(gfx,a,b,w,col);
        else for(w=S4,t=xLoc+seg[j][0]+S3,h=xLoc+seg[j][0]+cS,b=xLoc+seg[j][0],a=seg[j][1]+cS;b<h;b++,a--,w+=2)GFX_drawFastVLine(gfx,b,a,w,col);
        for (;b<t;b++,a++,w-=2)seg[j][2]?GFX_drawFastHLine(gfx,a,b,w,col):GFX_drawFastVLine(gfx,b,a,w,col);
        }
    }
}
// clang-format on

// Hour shown on the clock: 0-23 for 24-hour, 1-12 for 12-hour.
static uint8_t ClockHour(tm_t* tm, bool twelve) {
    if (!twelve) return tm->tm_hour;
    uint8_t hour = tm->tm_hour % 12;
    return hour ? hour : 12;
}

static void DrawTime(Adafruit_GFX* gfx, tm_t* tm, int16_t x, int16_t y, uint16_t cS, uint16_t nD, bool twelve) {
    Draw7Number(gfx, ClockHour(tm, twelve), x, y, cS, GFX_BLACK, GFX_WHITE, nD);
    x += (nD * (11 * cS + 2) - 2 * cS) + 2 * cS;
    GFX_fillRect(gfx, x, y + 4.5 * cS + 1, 2 * cS, 2 * cS, GFX_BLACK);
    GFX_fillRect(gfx, x, y + 13.5 * cS + 3, 2 * cS, 2 * cS, GFX_BLACK);
    x += 4 * cS;
    Draw7Number(gfx, tm->tm_min, x, y, cS, GFX_BLACK, GFX_WHITE, nD);
}

static void DrawClockH(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data, bool twelve) {
    uint8_t padding = large_layout(data) ? 100 : 40;
    GFX_setCursor(gfx, padding, 36);
    GFX_printf_styled(gfx, GFX_RED, GFX_WHITE, u8g2_font_helvB18_tn, "%d", tm->tm_year + YEAR0);
    GFX_printf_styled(gfx, GFX_BLACK, GFX_WHITE, u8g2_font_wqy12_t_lunar, "年");
    GFX_printf_styled(gfx, GFX_RED, GFX_WHITE, u8g2_font_helvB18_tn, "%02d", tm->tm_mon + 1);
    GFX_printf_styled(gfx, GFX_BLACK, GFX_WHITE, u8g2_font_wqy12_t_lunar, "月");
    GFX_printf_styled(gfx, GFX_RED, GFX_WHITE, u8g2_font_helvB18_tn, "%02d", tm->tm_mday);
    GFX_printf_styled(gfx, GFX_BLACK, GFX_WHITE, u8g2_font_wqy12_t_lunar, "日 ");

    GFX_setCursor(gfx, padding, 58);
    GFX_setFont(gfx, u8g2_font_wqy9_t_lunar);
    GFX_printf(gfx, "星期%s", Lunar_DayString[tm->tm_wday]);
    GFX_setCursor(gfx, 138, 58);
    GFX_printf(gfx, "%s%s%s", Lunar_MonthLeapString[Lunar->IsLeap], Lunar_MonthString[Lunar->Month],
               Lunar_DateString[Lunar->Date]);

    DrawBattery(gfx, data->width - padding, 25, 20, data->voltage);

    char ssid[5] = {0};
    int16_t ssid_len = strlen(data->ssid);
    int16_t sw = GFX_getUTF8Width(gfx, "25℃[1234]");
    memcpy(ssid, &data->ssid[ssid_len - 4], 4);
    GFX_setCursor(gfx, data->width - padding - sw - 2, 58);
    GFX_setFont(gfx, u8g2_font_wqy9_t_lunar);
    GFX_printf(gfx, "%d℃[%s]", data->temperature, ssid);

    GFX_drawFastHLine(gfx, padding - 10, 68, data->width - 2 * (padding - 10), GFX_BLACK);

    uint16_t cS = data->height / 45;
    uint16_t nD = 2;
    uint16_t time_width = 2 * (nD * (11 * cS + 2) - 2 * cS) + 4 * cS;
    uint16_t time_height = 20 * cS + 4;
    int16_t time_layout_w = twelve ? time_width + time_height / 2 : time_width;  // room for the AM/PM label
    int16_t time_x = (data->width - time_layout_w) / 2;
    int16_t time_y = (68 + (data->height - 68)) / 2 - time_height / 2;
    DrawTime(gfx, tm, time_x, time_y, cS, nD, twelve);
    if (twelve) {
        // AM/PM label to the right of the minutes, sitting on the baseline of the digits
        GFX_setCursor(gfx, time_x + time_width + 2 * cS, time_y + time_height);
        GFX_printf_styled(gfx, GFX_RED, GFX_WHITE, u8g2_font_helvB18_tn, "%s", tm->tm_hour >= 12 ? "PM" : "AM");
    }

    GFX_drawFastHLine(gfx, padding - 10, data->height - 68, data->width - 2 * (padding - 10), GFX_BLACK);

    GFX_setCursor(gfx, padding, data->height - 68 + 30);
    GFX_setFont(gfx, u8g2_font_wqy12_t_lunar);
    GFX_printf(gfx, "%s%s", Lunar_StemStrig[LUNAR_GetStem(Lunar)], Lunar_BranchStrig[LUNAR_GetBranch(Lunar)]);
    GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
    GFX_printf(gfx, "%s", Lunar_ZodiacString[LUNAR_GetZodiac(Lunar)]);
    GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
    GFX_printf(gfx, "年");

    GFX_setCursor(gfx, padding, data->height - 68 + 30 + 20);
    GFX_printf(gfx, "%d周", GetWeekOfYear(tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_wday));

    uint8_t day = 0;
    uint8_t JQday = GetJieQiStr(tm->tm_year + YEAR0, tm->tm_mon + 1, tm->tm_mday, &day);
    if (day == 0) {
        GFX_setCursor(gfx, data->width - GFX_getUTF8Width(gfx, "小暑") - padding, data->height - 68 + 30);
        GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
        GFX_printf(gfx, "%s", JieQiStr[JQday % 24]);
    } else {
        GFX_setCursor(gfx, data->width - GFX_getUTF8Width(gfx, "离小暑") - padding, data->height - 68 + 30);
        GFX_printf(gfx, "离%");
        GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
        GFX_printf(gfx, "%s", JieQiStr[JQday % 24]);
        GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
        char buf[15] = {0};
        snprintf(buf, sizeof(buf), "还有%d天", day);
        GFX_setCursor(gfx, data->width - GFX_getUTF8Width(gfx, buf) - padding, data->height - 68 + 30 + 20);
        GFX_printf(gfx, buf);
    }
}

static void DrawClock(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    DrawClockH(gfx, tm, Lunar, data, false);  // 24-hour
}

/* ----------------------------------------------------------------------
 * Faces copied from the hema213 project (MODE_CALENDAR / MODE_CLOCK).
 * MODE_CALENDAR_LUNAR and MODE_CLOCK_12H use these original hema213 faces.
 * The helpers are "Legacy"-prefixed because VN-213's GUI already provides
 * same-named helpers with different signatures for its own layouts, so the
 * names must not clash.
 * ---------------------------------------------------------------------- */

static void LegacyDrawTime(Adafruit_GFX *gfx, tm_t *tm, int16_t x, int16_t y, uint16_t cS, uint16_t nD)
{
    Draw7Number(gfx, tm->tm_hour, x, y, cS, GFX_BLACK, GFX_WHITE, nD);
    x += (nD * (11 * cS + 2) - 2 * cS) + 2 * cS;
    GFX_fillRect(gfx, x, y + 4.5 * cS + 1, 2 * cS, 2 * cS, GFX_BLACK);
    GFX_fillRect(gfx, x, y + 13.5 * cS + 3, 2 * cS, 2 * cS, GFX_BLACK);
    x += 4 * cS;
    Draw7Number(gfx, tm->tm_min, x, y, cS, GFX_BLACK, GFX_WHITE, nD);
}

/* Language-aware short weekday name (index 0 = Sunday), like VN-213's own layouts. */
static const char* L_WdayShort(gui_data_t* data, uint8_t wday)
{
    if (data->lang == GUI_LANG_VI) {
        static const char* const v[7] = {"CN", "T2", "T3", "T4", "T5", "T6", "T7"};
        return v[wday];
    }
    if (data->lang == GUI_LANG_EN) {
        static const char* const e[7] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
        return e[wday];
    }
    return Lunar_DayString[wday];  // GUI_LANG_ZH
}

/* Language-aware full weekday name. */
static const char* L_Wday(gui_data_t* data, uint8_t wday)
{
    if (data->lang == GUI_LANG_VI) {
        static const char* const v[7] = {"Chủ nhật", "Thứ hai", "Thứ ba", "Thứ tư", "Thứ năm", "Thứ sáu", "Thứ bảy"};
        return v[wday];
    }
    if (data->lang == GUI_LANG_EN) {
        static const char* const e[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
        return e[wday];
    }
    return Lunar_DayString[wday];  // GUI_LANG_ZH, used with a "星期" prefix by callers
}

static void LegacyDrawWeekHeader(Adafruit_GFX *gfx, int16_t x, int16_t y, gui_data_t* data)
{
    GFX_fillRect(gfx, x, y, 128 + 24 + 24, 16, GFX_RED);
    GFX_fillRect(gfx, x + 24, y, 128, 16, GFX_BLACK);
    GFX_setFont(gfx, u8g2_font_wqy9_t_lunar);
    for (int i = 0; i < 7; i++)
    {
        GFX_setTextColor(gfx, GFX_WHITE, (i > 0 && i < 6) ? GFX_BLACK : GFX_RED);
        GFX_setCursor(gfx, x + 4 + i * 24, y + 12);
        GFX_printf(gfx, "%s", L_WdayShort(data, i));
    }
}

static void LegacyDrawCalDate(Adafruit_GFX *gfx, int16_t x, int16_t y, tm_t *tm)
{
    GFX_setCursor(gfx, x, y);
    GFX_printf_styled(gfx, GFX_RED, GFX_WHITE, u8g2_font_helvB14_tn, "%d-%d", tm->tm_year + YEAR0, tm->tm_mon + 1);

    if (tm->tm_mday > 9)
        Draw7Number(gfx, tm->tm_mday, x, y - 72 - 8, 3, GFX_BLACK, GFX_WHITE, 2);
    else
        Draw7Number(gfx, tm->tm_mday, x + 16, y - 72 - 8, 3, GFX_BLACK, GFX_WHITE, 1);
}

static void LegacyDrawDateHeader(Adafruit_GFX *gfx, int16_t x, int16_t y, tm_t *tm, struct Lunar_Date *Lunar,
                                 gui_data_t *data)
{
    LegacyDrawCalDate(gfx, x, y, tm);
    GFX_setFont(gfx, u8g2_font_wqy9_t_lunar);
    DrawBattery(gfx, 224 - 46, 0, 20, data->voltage);  // VN-213 voltage display (millivolts)
    GFX_drawFastVLine(gfx, 224 - 46, 24, 152 - 24, GFX_RED);
    GFX_setCursor(gfx, x, y + 12);
    GFX_printf(gfx, "%s%s%s", Lunar_MonthLeapString[Lunar->IsLeap], Lunar_MonthString[Lunar->Month],
               Lunar_DateString[Lunar->Date]);
    GFX_setCursor(gfx, x, y + 12 + 14);
    GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
    GFX_printf(gfx, "%s%s%s", Lunar_StemStrig[LUNAR_GetStem(Lunar)], Lunar_BranchStrig[LUNAR_GetBranch(Lunar)],
               Lunar_ZodiacString[LUNAR_GetZodiac(Lunar)]);
    GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
    if (data->lang == GUI_LANG_VI)
        GFX_printf(gfx, " năm");
    else if (data->lang == GUI_LANG_EN)
        GFX_printf(gfx, "");
    else
        GFX_printf(gfx, "年");  // GUI_LANG_ZH
}

static void LegacyDrawMonthDays(Adafruit_GFX *gfx, tm_t *tm, struct Lunar_Date *Lunar)
{
    uint8_t firstDayWeek = get_first_day_week(tm->tm_year + YEAR0, tm->tm_mon + 1);
    uint8_t monthMaxDays = thisMonthMaxDays(tm->tm_year + YEAR0, tm->tm_mon + 1);

    for (uint8_t i = 0; i < monthMaxDays; i++)
    {
        uint8_t day = i + 1;
        int16_t week = (firstDayWeek + i) % 7;
        bool weekend = (week == 0) || (week == 6);
        int16_t x = week * 24;
        int16_t y = 21 + (firstDayWeek + i) / 7 * 18;

        if (day == tm->tm_mday)
        {
            GFX_fillCircle(gfx, x + 10, y + 4, 12, GFX_RED);
            GFX_setTextColor(gfx, GFX_WHITE, GFX_RED);
        }
        else
        {
            GFX_setTextColor(gfx, weekend ? GFX_RED : GFX_BLACK, GFX_WHITE);
        }

        GFX_setFont(gfx, u8g2_font_helvB14_tn);
        GFX_setCursor(gfx, x + (day < 10 ? 6 : 2), y + 10);
        GFX_printf(gfx, "%d", day);
    }
}

static void LegacyDrawCalendar(Adafruit_GFX *gfx, tm_t *tm, struct Lunar_Date *Lunar, gui_data_t *data)
{
    LegacyDrawWeekHeader(gfx, 0, 0, data);
    LegacyDrawDateHeader(gfx, 228 - 46, 128 - 36, tm, Lunar, data);
    LegacyDrawMonthDays(gfx, tm, Lunar);
}

static void LegacyDrawTemperature(Adafruit_GFX *gfx, int16_t x, int16_t y, int8_t temp)
{
    GFX_setCursor(gfx, x, y);
    GFX_setFont(gfx, u8g2_font_wqy9_t_lunar);
    GFX_printf(gfx, "%d℃", temp);
}

static void LegacyDrawClock(Adafruit_GFX *gfx, tm_t *tm, struct Lunar_Date *Lunar, gui_data_t *data)
{
    GFX_setCursor(gfx, 0, 14);
    GFX_printf_styled(gfx, GFX_RED, GFX_WHITE, u8g2_font_helvB14_tn, "%d-%2d-%2d", tm->tm_year + YEAR0,
                      tm->tm_mon + 1, tm->tm_mday);

    GFX_setCursor(gfx, 100, 14);
    GFX_setFont(gfx, u8g2_font_wqy12_t_lunar);
    if (data->lang == GUI_LANG_VI)
        GFX_printf(gfx, "%s %s%s%s", L_Wday(data, tm->tm_wday), Lunar_MonthLeapString[Lunar->IsLeap],
                   Lunar_MonthString[Lunar->Month], Lunar_DateString[Lunar->Date]);
    else if (data->lang == GUI_LANG_EN)
        GFX_printf(gfx, "%s %s%s%s", L_Wday(data, tm->tm_wday), Lunar_MonthLeapString[Lunar->IsLeap],
                   Lunar_MonthString[Lunar->Month], Lunar_DateString[Lunar->Date]);
    else
        GFX_printf(gfx, "星期%s %s%s%s", Lunar_DayString[tm->tm_wday], Lunar_MonthLeapString[Lunar->IsLeap],
                   Lunar_MonthString[Lunar->Month], Lunar_DateString[Lunar->Date]);

    LegacyDrawTime(gfx, tm, 32, 20, 4, 2);

    char shortssid[5] = {0};
    memcpy(shortssid, data->ssid + 8, 4);
    shortssid[4] = '\0';

    GFX_setCursor(gfx, 0, 120);
    GFX_setFont(gfx, u8g2_font_wqy12_t_lunar);
    if (data->lang == GUI_LANG_VI)
        GFX_printf(gfx, "Năm %s %s", Lunar_StemStrig[LUNAR_GetStem(Lunar)], Lunar_BranchStrig[LUNAR_GetBranch(Lunar)]);
    else if (data->lang == GUI_LANG_EN)
        GFX_printf(gfx, "%s %s", Lunar_StemStrig[LUNAR_GetStem(Lunar)], Lunar_BranchStrig[LUNAR_GetBranch(Lunar)]);
    else
        GFX_printf(gfx, "%s%s%s年", Lunar_StemStrig[LUNAR_GetStem(Lunar)], Lunar_BranchStrig[LUNAR_GetBranch(Lunar)],
                   Lunar_ZodiacString[LUNAR_GetZodiac(Lunar)]);

    uint8_t day = 0;
    uint8_t JQday = GetJieQiStr(tm->tm_year + YEAR0, tm->tm_mon + 1, tm->tm_mday, &day);
    GFX_setCursor(gfx, 64 + 8, 120);
    if (day == 0)
    {
        GFX_printf(gfx, "%s", JieQiStr[JQday % 24]);
    }
    else
    {
        if (data->lang == GUI_LANG_VI)
            GFX_printf(gfx, "còn %d ngày [%s]", day, shortssid);
        else if (data->lang == GUI_LANG_EN)
            GFX_printf(gfx, "%d days [%s]", day, shortssid);
        else
            GFX_printf(gfx, "离%s%d天 [%s]", JieQiStr[JQday % 24], day, shortssid);
    }
    DrawBattery(gfx, 230 + 17, 120 - 9, 20, data->voltage);  // VN-213 voltage display (millivolts)
    LegacyDrawTemperature(gfx, 228, 120 - 9 - 6, data->temperature);
}

static void DrawClock12H(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    LegacyDrawClock(gfx, tm, Lunar, data);  // hema213 MODE_CLOCK face (clock with AM/PM)
}

static void DrawCalendarLunar(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    LegacyDrawCalendar(gfx, tm, Lunar, data);  // hema213 MODE_CALENDAR face (calendar with lunar info)
}

/* ---------------------------------------------------------------------------
 * Small-panel layouts (2.13", 128x250), Vietnamese or English
 * ------------------------------------------------------------------------- */

#ifdef GUI_SMALL_ONLY
// Build for 128x250 panels only: the layouts for larger panels are left out.
#define small_layout(data) 1
#else
#define small_layout(data) ((data)->width == 128 && (data)->height == 250)
#endif

// GUI_NO_ZH leaves out Chinese: its fonts, festivals and solar terms.
#ifdef GUI_NO_ZH
#define IS_ZH(data) 0
#else
#define IS_ZH(data) ((data)->lang == GUI_LANG_ZH)
#endif

// GUI_NO_VI leaves out Vietnamese: its glyphs, holidays and lunar tables.
#ifdef GUI_NO_VI
#define IS_VI(data) 0
#else
#define IS_VI(data) ((data)->lang == GUI_LANG_VI)
#endif

// Indexed by gui_lang_t. Chinese text uses the wqy fonts, which only hold the characters of tools/font.txt.
static const char* const S_WeekdayShort[3][7] = {
    {"CN", "T2", "T3", "T4", "T5", "T6", "T7"},
    {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"},
    {"日", "一", "二", "三", "四", "五", "六"},
};
static const char* const S_Weekday[3][7] = {
    {"Chủ nhật", "Thứ hai", "Thứ ba", "Thứ tư", "Thứ năm", "Thứ sáu", "Thứ bảy"},
    {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
    {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"},
};
static const char* const S_Month[12] = {"January", "February", "March",     "April",   "May",      "June",
                                        "July",    "August",   "September", "October", "November", "December"};
// Indexed like LUNAR_GetStem / LUNAR_GetBranch (lunar year % 10, % 12)
static const char* const S_Stem[10] = {"Canh", "Tân", "Nhâm", "Quý", "Giáp", "Ất", "Bính", "Đinh", "Mậu", "Kỷ"};
static const char* const S_Branch[12] = {"Thân", "Dậu", "Tuất", "Hợi", "Tý",  "Sửu",
                                         "Dần",  "Mão", "Thìn", "Tỵ",  "Ngọ", "Mùi"};
static const char* const S_Zodiac[12] = {"Monkey", "Rooster", "Dog",    "Pig",   "Rat",   "Ox",
                                         "Tiger",  "Rabbit",  "Dragon", "Snake", "Horse", "Goat"};

typedef struct {
    uint8_t month;
    uint8_t day;
    uint8_t off;  // public holiday: shown in red in the month grid
    const char* name;
} S_Holiday;

#ifndef GUI_NO_VI
// Vietnam
static const S_Holiday S_HolidaysVI[] = {
    {1, 1, 1, "Năm mới"},        {2, 14, 0, "Valentine"},  {3, 8, 0, "Quốc tế Phụ nữ"}, {4, 30, 1, "Thống nhất"},
    {5, 1, 1, "Lao động"},       {6, 1, 0, "Thiếu nhi"},   {9, 2, 1, "Quốc khánh"},     {10, 20, 0, "Phụ nữ VN"},
    {11, 20, 0, "Nhà giáo"},     {12, 22, 0, "Quân đội"},  {12, 24, 0, "Đêm Noel"},     {12, 25, 0, "Giáng sinh"},
};
static const S_Holiday S_HolidaysVILunar[] = {
    {1, 1, 1, "Mùng 1 Tết"}, {1, 2, 1, "Mùng 2 Tết"}, {1, 3, 1, "Mùng 3 Tết"}, {1, 15, 0, "Rằm tháng Giêng"},
    {3, 10, 1, "Giỗ Tổ"},    {4, 15, 0, "Phật đản"},  {5, 5, 0, "Đoan ngọ"},   {7, 15, 0, "Vu Lan"},
    {8, 15, 0, "Trung thu"}, {12, 23, 0, "Ông Táo"},
};
#endif
#ifndef GUI_NO_EN
// United States, fixed dates
static const S_Holiday S_HolidaysEN[] = {
    {1, 1, 1, "New Year's Day"}, {2, 14, 0, "Valentine's"},  {6, 19, 1, "Juneteenth"},   {7, 4, 1, "July 4th"},
    {10, 31, 0, "Halloween"},    {11, 11, 1, "Veterans Day"}, {12, 24, 0, "Christmas Eve"}, {12, 25, 1, "Christmas"},
    {12, 31, 0, "New Year's Eve"},
};
// United States, n-th weekday of a month (nth 5: the last one)
static const struct {
    uint8_t month, wday, nth, off;
    const char* name;
} S_HolidaysENFloating[] = {
    {1, 1, 3, 1, "MLK Day"},      {2, 1, 3, 1, "Presidents Day"}, {5, 0, 2, 0, "Mother's Day"},
    {5, 1, 5, 1, "Memorial Day"}, {6, 0, 3, 0, "Father's Day"},   {9, 1, 1, 1, "Labor Day"},
    {10, 1, 2, 1, "Columbus Day"}, {11, 4, 4, 1, "Thanksgiving"},
};
#endif

#ifndef GUI_NO_VI
// Lunar date of the day after year/month/day
static void S_NextDayLunar(struct Lunar_Date* lunar, uint16_t year, uint8_t month, uint8_t day) {
    if (day < thisMonthMaxDays(year, month)) {
        day++;
    } else {
        day = 1;
        if (++month > 12) {
            month = 1;
            year++;
        }
    }
    LUNAR_SolarToLunar(lunar, year, month, day);
}
#endif

// Holiday of a day in the calendar that goes with the display language: Vietnam, United States
// or China. `lunar` is the day's lunar date, or NULL when lunar info is turned off.
// Returns the name (in `buf` or static storage) or NULL; *off says whether it is a day off.
static const char* S_GetHoliday(gui_data_t* data, uint16_t year, uint8_t month, uint8_t day, uint8_t wday,
                                struct Lunar_Date* lunar, char* buf, bool* off) {
    *off = false;
    if (IS_ZH(data)) {
        struct Lunar_Date none = {0};
        bool work = false;
        if (year == HOLIDAY_YEAR && GetHoliday(month, day, &work)) *off = !work;
        return GetFestival(year, month, day, wday, lunar ? lunar : &none, buf) ? buf : NULL;
    }
#ifndef GUI_NO_VI
    if (IS_VI(data)) {
        if (lunar) {
            for (uint8_t i = 0; i < ARRAY_SIZE(S_HolidaysVILunar); i++) {
                const S_Holiday* h = &S_HolidaysVILunar[i];
                if (!lunar->IsLeap && lunar->Month == h->month && lunar->Date == h->day) {
                    *off = h->off;
                    return h->name;
                }
            }
            if (lunar->Month == 12 && lunar->Date >= 29) {  // the day before Tet
                struct Lunar_Date next;
                S_NextDayLunar(&next, year, month, day);
                if (next.Month == 1 && next.Date == 1) {
                    *off = true;
                    return "Giao thừa";
                }
            }
        }
        for (uint8_t i = 0; i < ARRAY_SIZE(S_HolidaysVI); i++) {
            const S_Holiday* h = &S_HolidaysVI[i];
            if (month == h->month && day == h->day) {
                *off = h->off;
                return h->name;
            }
        }
        return NULL;
    }
#endif
#ifndef GUI_NO_EN
    for (uint8_t i = 0; i < ARRAY_SIZE(S_HolidaysENFloating); i++) {
        uint8_t nth = S_HolidaysENFloating[i].nth;
        bool match = nth == 5 ? day + 7 > thisMonthMaxDays(year, month) : (day - 1) / 7 + 1 == nth;
        if (month == S_HolidaysENFloating[i].month && wday == S_HolidaysENFloating[i].wday && match) {
            *off = S_HolidaysENFloating[i].off;
            return S_HolidaysENFloating[i].name;
        }
    }
    for (uint8_t i = 0; i < ARRAY_SIZE(S_HolidaysEN); i++) {
        const S_Holiday* h = &S_HolidaysEN[i];
        if (month == h->month && day == h->day) {
            *off = h->off;
            return h->name;
        }
    }
#endif
    return NULL;
}

// Chinese: festivals only, solar terms do not count as holidays here
static bool S_IsSolarTerm(const char* name) {
    for (uint8_t i = 0; i < 24; i++) {
        if (strncmp(name, JieQiStr[i], strlen(JieQiStr[i])) == 0) return true;
    }
    return false;
}

// Text of the "next holiday" line: the first day off (any festival, for Chinese) after the given day.
// Cached, as the search runs for every page of a frame.
static const char* S_NextHoliday(gui_data_t* data, uint16_t year, uint8_t month, uint8_t day, uint8_t wday) {
    static uint32_t cache_key = 0;
    static char text[56];
    uint32_t key = ((uint32_t)year << 16) | (month << 8) | day | ((uint32_t)data->lang << 28) |
                   ((uint32_t)data->lunar << 31);
    if (key == cache_key) return text;
    cache_key = key;
    text[0] = '\0';

    uint16_t y = year;
    uint8_t m = month, d = day;
    for (uint16_t n = 1; n <= 366; n++) {
        if (d < thisMonthMaxDays(y, m)) {
            d++;
        } else {
            d = 1;
            if (++m > 12) {
                m = 1;
                y++;
            }
        }
        wday = (wday + 1) % 7;

        struct Lunar_Date lunar;
        char buf[24];
        bool off;
        if (data->lunar) {
            LUNAR_SolarToLunar(&lunar, y, m, d);
            if (lunar.Month == 0) break;  // past the end of the lunar tables
        }
        const char* name = S_GetHoliday(data, y, m, d, wday, data->lunar ? &lunar : NULL, buf, &off);
        if (name == NULL) continue;
        if (IS_ZH(data)) {
            if (S_IsSolarTerm(name)) continue;
            snprintf(text, sizeof(text), "离%s还有%d天", name, n);  // the font has no other wording
        } else if (!off) {
            continue;
        } else if (IS_VI(data)) {
            snprintf(text, sizeof(text), "Ngày lễ tiếp: %02d/%02d/%d %s", d, m, y, name);
        } else {
            snprintf(text, sizeof(text), "Next: %.3s %d, %d %s", S_Month[m - 1], d, y, name);
        }
        break;
    }
    return text;
}

static void S_Text(Adafruit_GFX* gfx, int16_t x, int16_t baseline, const uint8_t* font, uint16_t color,
                   const char* str) {
    GFX_setFont(gfx, font);
    GFX_setFontMode(gfx, 1);  // transparent
    GFX_setTextColor(gfx, color, GFX_WHITE);
    GFX_setCursor(gfx, x, baseline);
    GFX_printf(gfx, "%s", str);
}

static void S_TextCentered(Adafruit_GFX* gfx, int16_t cx, int16_t baseline, const uint8_t* font, uint16_t color,
                           const char* str) {
    GFX_setFont(gfx, font);
    S_Text(gfx, cx - GFX_getUTF8Width(gfx, str) / 2, baseline, font, color, str);
}

static void S_TextRight(Adafruit_GFX* gfx, int16_t right, int16_t baseline, const uint8_t* font, uint16_t color,
                        const char* str) {
    GFX_setFont(gfx, font);
    S_Text(gfx, right - GFX_getUTF8Width(gfx, str), baseline, font, color, str);
}

static const char* S_ShortId(gui_data_t* data) {
    size_t len = strlen(data->ssid);
    return len > 4 ? &data->ssid[len - 4] : data->ssid;
}

// Today's marker: red circle on today's cell, drawn first so header/days go on top.
static void S_DrawCalendarTodayMarker(Adafruit_GFX* gfx, tm_t* tm,
                                      int16_t col_x, int16_t col_w,
                                      int16_t row_cy, int16_t row_h,
                                      uint8_t offset, bool six_rows) {
    uint8_t cell = offset + tm->tm_mday - 1;
    GFX_fillCircle(gfx, col_x + (cell % 7) * col_w + col_w / 2,
                   row_cy + (cell / 7) * row_h, six_rows ? 10 : 11, GFX_RED);
}

// Weekday header: colored background + short weekday name per column.
static void S_DrawCalendarWeekHeader(Adafruit_GFX* gfx, gui_data_t* data,
                                     int16_t col_x, int16_t col_w, int16_t grid_w,
                                     int16_t head_h, bool zh) {
    for (uint8_t i = 0; i < 7; i++) {
        uint8_t wday = (data->week_start + i) % 7;
        uint16_t bg = (wday == 0 || wday == 6) ? GFX_RED : GFX_BLACK;
        int16_t x0 = i == 0 ? 0 : col_x + i * col_w;
        int16_t x1 = i == 6 ? grid_w : col_x + (i + 1) * col_w;
        GFX_fillRect(gfx, x0, 0, x1 - x0, head_h, bg);
        S_TextCentered(gfx, col_x + i * col_w + col_w / 2, head_h - 3,
                       zh ? u8g2_font_wqy9_t_lunar : font_ui_r14,
                       GFX_WHITE, S_WeekdayShort[data->lang][wday]);
    }
}

// Day numbers grid. Writes today's holiday name (or "") into today_holiday.
static void S_DrawCalendarDays(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar,
                               gui_data_t* data, uint16_t year, uint8_t month,
                               int16_t col_x, int16_t col_w, int16_t row_cy, int16_t row_h,
                               uint8_t offset, uint8_t first_wday, uint8_t days,
                               char today_holiday[24]) {
    today_holiday[0] = '\0';
    for (uint8_t day = 1; day <= days; day++) {
        uint8_t cell = offset + day - 1;
        uint8_t wday = (first_wday + day - 1) % 7;
        struct Lunar_Date day_lunar;
        char name_buf[24];
        bool off;
        if (data->lunar) LUNAR_SolarToLunar(&day_lunar, year, month, day);
        const char* name = S_GetHoliday(data, year, month, day, wday,
                                        data->lunar ? &day_lunar : NULL, name_buf, &off);
        if (name && day == tm->tm_mday) snprintf(today_holiday, 24, "%s", name);
        uint16_t color = (wday == 0 || wday == 6 || off) ? GFX_RED : GFX_BLACK;
        if (day == tm->tm_mday) color = GFX_WHITE;
        char buf[24];
        snprintf(buf, sizeof(buf), "%d", day);
        S_TextCentered(gfx, col_x + (cell % 7) * col_w + col_w / 2,
                       row_cy + (cell / 7) * row_h + 6, font_ui_b16, color, buf);
    }
}

// Next-holiday line under the grid.
static void S_DrawCalendarNextHoliday(Adafruit_GFX* gfx, gui_data_t* data,
                                      uint16_t year, uint8_t month, tm_t* tm,
                                      int16_t grid_w, const uint8_t* info_font) {
    const char* next = S_NextHoliday(data, year, month, tm->tm_mday, tm->tm_wday);
    GFX_setFont(gfx, info_font);
    if (GFX_getUTF8Width(gfx, next) > grid_w - 4) {
        const char* colon = strchr(next, ':');
        if (colon) next = colon + 2;
    }
    S_TextCentered(gfx, grid_w / 2, 123, info_font, GFX_BLACK, next);
}

// Info-panel divider lines.
static void S_DrawCalendarInfoPanelLines(Adafruit_GFX* gfx, gui_data_t* data,
                                         int16_t grid_w, int16_t W) {
    GFX_drawFastVLine(gfx, grid_w, 0, data->width, GFX_BLACK);
    GFX_drawFastHLine(gfx, grid_w, 18, W - grid_w, GFX_BLACK);
    GFX_drawFastHLine(gfx, grid_w, 54, W - grid_w, GFX_BLACK);
    GFX_drawFastHLine(gfx, grid_w, 95, W - grid_w, GFX_BLACK);
}

// Battery (+ room temperature) in the info panel.
static void S_DrawCalendarBattery(Adafruit_GFX* gfx, gui_data_t* data,
                                  int16_t W, int16_t grid_w, char buf[24]) {
    const int16_t iw = 18, ih = 9, ix = W - 8 - iw, iy = 5;
    uint8_t level = batt_cal(data->voltage);
    GFX_drawRect(gfx, ix, iy, iw, ih, GFX_BLACK);
    GFX_fillRect(gfx, ix + iw, iy + 3, 2, 3, GFX_BLACK);
    GFX_fillRect(gfx, ix + 2, iy + 2, (iw - 4) * level / 100, ih - 4, GFX_BLACK);
    snprintf(buf, 24, "%d.%dV", data->voltage / 1000, (data->voltage % 1000) / 100);
    S_TextRight(gfx, ix - 4, 14, font_ui_r13, GFX_BLACK, buf);
    if (data->temperature > -40 && data->temperature < 85) {
        int16_t vw = GFX_getUTF8Width(gfx, buf);
        snprintf(buf, 24, "%d°C", data->temperature);
        if (ix - 4 - vw - 6 - GFX_getUTF8Width(gfx, buf) > grid_w)
            S_TextRight(gfx, ix - 4 - vw - 6, 14, font_ui_r13, GFX_BLACK, buf);
    }
}

// Year (+ lunar stem/branch/zodiac when lunar) in the info panel.
static void S_DrawCalendarYear(Adafruit_GFX* gfx, gui_data_t* data,
                               struct Lunar_Date* Lunar, int16_t panel_cx,
                               bool zh, const uint8_t* info_font,
                               int16_t W, int16_t grid_w, uint16_t year, char buf[24]) {
    snprintf(buf, 24, "%d", year);
    S_TextCentered(gfx, panel_cx, data->lunar ? 34 : 42, font_ui_b16, GFX_RED, buf);
    if (data->lunar) {
        if (zh)
            snprintf(buf, 24, "%s%s年 [%s]", Lunar_StemStrig[LUNAR_GetStem(Lunar)],
                     Lunar_BranchStrig[LUNAR_GetBranch(Lunar)], Lunar_ZodiacString[LUNAR_GetZodiac(Lunar)]);
        else if (IS_VI(data)) {
            snprintf(buf, 24, "Năm %s %s", S_Stem[LUNAR_GetStem(Lunar)], S_Branch[LUNAR_GetBranch(Lunar)]);
            GFX_setFont(gfx, info_font);
            if (GFX_getUTF8Width(gfx, buf) > W - grid_w - 5)
                snprintf(buf, 24, "%s %s", S_Stem[LUNAR_GetStem(Lunar)], S_Branch[LUNAR_GetBranch(Lunar)]);
        } else
            snprintf(buf, 24, "%s year", S_Zodiac[LUNAR_GetZodiac(Lunar)]);
        S_TextCentered(gfx, panel_cx, 50, info_font, GFX_BLACK, buf);
    }
}

// Month (+ lunar month/date when lunar) in the info panel.
static void S_DrawCalendarMonth(Adafruit_GFX* gfx, gui_data_t* data,
                                struct Lunar_Date* Lunar, int16_t panel_cx,
                                bool zh, const uint8_t* info_font,
                                int16_t W, int16_t grid_w, uint8_t month,
                                int16_t month_y, char buf[24]) {
    if (zh) {
        snprintf(buf, 24, "%d", month);
        GFX_setFont(gfx, font_ui_b16);
        int16_t dw = GFX_getUTF8Width(gfx, buf);
        GFX_setFont(gfx, u8g2_font_wqy12_t_lunar);
        int16_t x = panel_cx - (dw + 2 + GFX_getUTF8Width(gfx, "月")) / 2;
        S_Text(gfx, x, month_y, font_ui_b16, GFX_RED, buf);
        S_Text(gfx, x + dw + 2, month_y, u8g2_font_wqy12_t_lunar, GFX_RED, "月");
    } else {
        if (IS_VI(data))
            snprintf(buf, 24, "Tháng %d", month);
        else
            snprintf(buf, 24, "%s", S_Month[month - 1]);
        const uint8_t* month_font = font_ui_b16;
        GFX_setFont(gfx, month_font);
        if (GFX_getUTF8Width(gfx, buf) > W - grid_w - 4) month_font = font_ui_r13;
        S_TextCentered(gfx, panel_cx, month_y, month_font, GFX_RED, buf);
    }
    if (data->lunar) {
        if (zh)
            snprintf(buf, 24, "%s%s%s", Lunar_MonthLeapString[Lunar->IsLeap], Lunar_MonthString[Lunar->Month],
                     Lunar_DateString[Lunar->Date]);
        else
            snprintf(buf, 24, "%s %02d/%02d",
                     IS_VI(data) ? (Lunar->IsLeap ? "Nhuận" : "Âm lịch") : (Lunar->IsLeap ? "Leap" : "Lunar"),
                     Lunar->Date, Lunar->Month);
        S_TextCentered(gfx, panel_cx, 90, info_font, GFX_BLACK, buf);
    }
}

// Week number (+ device id, or today's holiday when it falls today).
static void S_DrawCalendarWeekNumber(Adafruit_GFX* gfx, gui_data_t* data, bool zh,
                                     tm_t* tm, int16_t panel_cx, const uint8_t* info_font,
                                     char buf[24], char today_holiday[24]) {
    uint8_t week = GetWeekOfYear(tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_wday);
    if (zh)
        snprintf(buf, 24, "%d周", week);
    else
        snprintf(buf, 24, "%s %d", IS_VI(data) ? "Tuần" : "Week", week);
    S_TextCentered(gfx, panel_cx, 109, info_font, GFX_RED, buf);
    if (today_holiday[0])
        S_TextCentered(gfx, panel_cx, 123, info_font, GFX_RED, today_holiday);
    else
        S_TextCentered(gfx, panel_cx, 123, font_ui_r13, GFX_BLACK, S_ShortId(data));
}

// Orchestrator: month grid on the left, info panel on the right.
static void S_DrawCalendar(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    const int16_t grid_w = 172;                 // month grid width, info panel starts here
    const int16_t col_w = 24, col_x = 2;        // day columns
    const int16_t head_h = 16;                  // weekday header height
    const int16_t panel_cx = (grid_w + data->height) / 2;
    const int16_t W = data->height;             // rotated: 250 wide

    uint16_t year = tm->tm_year + YEAR0;
    uint8_t month = tm->tm_mon + 1;
    bool zh = IS_ZH(data);
    const uint8_t* info_font = zh ? u8g2_font_wqy9_t_lunar : font_ui_r13;

    uint8_t first_wday = get_first_day_week(year, month);
    uint8_t offset = (first_wday - data->week_start + 7) % 7;
    uint8_t days = thisMonthMaxDays(year, month);
    // day rows: pitch and center of the first row; six-row months are packed to keep the last line free
    bool six_rows = offset + days > 35;
    const int16_t row_h = six_rows ? 15 : 18, row_cy = six_rows ? 24 : 25;

    char today_holiday[24] = {0};
    char buf[24];

    S_DrawCalendarTodayMarker(gfx, tm, col_x, col_w, row_cy, row_h, offset, six_rows);
    S_DrawCalendarWeekHeader(gfx, data, col_x, col_w, grid_w, head_h, zh);
    S_DrawCalendarDays(gfx, tm, Lunar, data, year, month,
                       col_x, col_w, row_cy, row_h, offset, first_wday, days, today_holiday);
    S_DrawCalendarNextHoliday(gfx, data, year, month, tm, grid_w, info_font);
    S_DrawCalendarInfoPanelLines(gfx, data, grid_w, W);

    S_DrawCalendarBattery(gfx, data, W, grid_w, buf);
    S_DrawCalendarYear(gfx, data, Lunar, panel_cx, zh, info_font, W, grid_w, year, buf);
    {
        int16_t month_y = data->lunar ? 72 : 81;
        S_DrawCalendarMonth(gfx, data, Lunar, panel_cx, zh, info_font, W, grid_w, month, month_y, buf);
    }
    S_DrawCalendarWeekNumber(gfx, data, zh, tm, panel_cx, info_font, buf, today_holiday);
}

// Battery voltage, top-right corner of the clock face.
static void S_DrawClockBattery(Adafruit_GFX* gfx, gui_data_t* data) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%d.%dV", data->voltage / 1000, (data->voltage % 1000) / 100);
    S_TextRight(gfx, data->width - 5, 16, font_ui_r13, GFX_BLACK, buf);
}

// Hour digits, AM/PM label (12-hour only), and the red divider line below them.
static void S_DrawClockHour(Adafruit_GFX* gfx, int16_t cx, tm_t* tm, bool twelve) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%02d", ClockHour(tm, twelve));
    S_TextCentered(gfx, cx, 100, font_ui_digits, GFX_RED, buf);
    if (twelve)  // AM/PM label under the hour; the divider moves down to stay clear of it
        S_TextCentered(gfx, cx, 112, font_ui_b20, GFX_RED, tm->tm_hour >= 12 ? "PM" : "AM");
    GFX_drawFastHLine(gfx, cx - 28, twelve ? 140 : 112, 56, GFX_RED);
}

// Minute digits below the divider.
static void S_DrawClockMinutes(Adafruit_GFX* gfx, int16_t cx, tm_t* tm) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%02d", tm->tm_min);
    S_TextCentered(gfx, cx, 194, font_ui_digits, GFX_BLACK, buf);
}

// Weekday name below the minutes.
static void S_DrawClockWeekday(Adafruit_GFX* gfx, int16_t cx, tm_t* tm, gui_data_t* data) {
    S_TextCentered(gfx, cx, 220, IS_ZH(data) ? u8g2_font_wqy12_t_lunar : font_ui_b22, GFX_RED,
                   S_Weekday[data->lang][tm->tm_wday]);
}

// Date line at the bottom of the clock face.
static void S_DrawClockDate(Adafruit_GFX* gfx, int16_t cx, tm_t* tm) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%02d/%02d/%d", tm->tm_mday, tm->tm_mon + 1, tm->tm_year + YEAR0);
    S_TextCentered(gfx, cx, 245, font_ui_b20, GFX_BLACK, buf);
}

// Clock, portrait 128x250: hour over minute, weekday and date below.
static void S_DrawClockH(Adafruit_GFX* gfx, tm_t* tm, gui_data_t* data, bool twelve) {
    const int16_t cx = data->width / 2;

    S_DrawClockBattery(gfx, data);
    S_DrawClockHour(gfx, cx, tm, twelve);
    S_DrawClockMinutes(gfx, cx, tm);
    S_DrawClockWeekday(gfx, cx, tm, data);
    S_DrawClockDate(gfx, cx, tm);
}

static void S_DrawClock(Adafruit_GFX* gfx, tm_t* tm, gui_data_t* data) {
    S_DrawClockH(gfx, tm, data, false);  // 24-hour
}

static void S_DrawClock12H(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    LegacyDrawClock(gfx, tm, Lunar, data);  // hema213 MODE_CLOCK face (clock with AM/PM)
}

static void S_DrawCalendarLunar(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    LegacyDrawCalendar(gfx, tm, Lunar, data);  // hema213 MODE_CALENDAR face (calendar with lunar info)
}

#ifndef GUI_NO_RANDOM
// A suit symbol of half-height s centred on (cx, cy). suit: 0 spades, 1 hearts, 2 diamonds, 3 clubs.
static void S_DrawSuit(Adafruit_GFX* gfx, int16_t cx, int16_t cy, int16_t s, uint8_t suit, uint16_t color) {
    int16_t r = s / 2;
    switch (suit) {
        case 1:  // heart: two lobes over a point
            GFX_fillCircle(gfx, cx - r, cy - r / 2, r, color);
            GFX_fillCircle(gfx, cx + r, cy - r / 2, r, color);
            GFX_fillTriangle(gfx, cx - 2 * r + 1, cy - r / 2 + r / 3, cx + 2 * r - 1, cy - r / 2 + r / 3, cx, cy + s,
                             color);
            break;
        case 2:  // diamond
            GFX_fillTriangle(gfx, cx, cy - s, cx - s * 3 / 4, cy, cx + s * 3 / 4, cy, color);
            GFX_fillTriangle(gfx, cx, cy + s, cx - s * 3 / 4, cy, cx + s * 3 / 4, cy, color);
            break;
        case 0:  // spade: an upside-down heart on a stem
            GFX_fillCircle(gfx, cx - r, cy + r / 3, r, color);
            GFX_fillCircle(gfx, cx + r, cy + r / 3, r, color);
            GFX_fillTriangle(gfx, cx - 2 * r + 1, cy + r / 3 - r / 3, cx + 2 * r - 1, cy + r / 3 - r / 3, cx, cy - s,
                             color);
            GFX_fillTriangle(gfx, cx, cy, cx - r * 2 / 3, cy + s, cx + r * 2 / 3, cy + s, color);
            break;
        default: {  // club: three leaves on a stem
            int16_t lr = s * 9 / 20;
            GFX_fillCircle(gfx, cx, cy - s + lr, lr, color);
            GFX_fillCircle(gfx, cx - s + lr, cy + lr / 3, lr, color);
            GFX_fillCircle(gfx, cx + s - lr, cy + lr / 3, lr, color);
            GFX_fillCircle(gfx, cx, cy, lr / 2, color);
            GFX_fillTriangle(gfx, cx, cy, cx - r * 2 / 3, cy + s, cx + r * 2 / 3, cy + s, color);
            break;
        }
    }
}

static void S_DrawDie(Adafruit_GFX* gfx, int16_t x, int16_t y, int16_t size, uint8_t value) {
    // pip positions on a 3x3 grid, bit n = cell n (row by row)
    static const uint16_t pips[7] = {0, 0x010, 0x044, 0x054, 0x145, 0x155, 0x16D};
    GFX_drawRoundRect(gfx, x, y, size, size, size / 6, GFX_BLACK);
    GFX_drawRoundRect(gfx, x + 1, y + 1, size - 2, size - 2, size / 6 - 1, GFX_BLACK);
    int16_t step = size * 3 / 11, cx = x + size / 2, cy = y + size / 2;
    for (uint8_t i = 0; i < 9; i++) {
        if (!(pips[value <= 6 ? value : 0] & (1 << i))) continue;
        uint16_t color = value == 1 ? GFX_RED : GFX_BLACK;
        GFX_fillCircle(gfx, cx + (i % 3 - 1) * step, cy + (i / 3 - 1) * step, value == 1 ? size / 8 : size / 12,
                       color);
    }
}

// covered: only the left part shows (another card lies on it), so the bottom-right index is left out
static void S_DrawCard(Adafruit_GFX* gfx, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t card, bool covered) {
    static const char* const ranks[13] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    uint8_t rank = card % 13, suit = (card / 13) % 4;
    uint16_t color = (suit == 1 || suit == 2) ? GFX_RED : GFX_BLACK;
    GFX_fillRoundRect(gfx, x, y, w, h, 7, GFX_WHITE);  // cards may overlap
    GFX_drawRoundRect(gfx, x, y, w, h, 7, GFX_BLACK);
    GFX_drawRoundRect(gfx, x + 1, y + 1, w - 2, h - 2, 6, GFX_BLACK);
    // corners
    S_TextCentered(gfx, x + 15, y + 23, font_ui_b22, color, ranks[rank]);
    S_DrawSuit(gfx, x + 15, y + 35, 6, suit, color);
    if (!covered) {
        S_TextCentered(gfx, x + w - 15, y + h - 22, font_ui_b22, color, ranks[rank]);
        S_DrawSuit(gfx, x + w - 15, y + h - 11, 6, suit, color);
    }
    // middle
    S_DrawSuit(gfx, x + w / 2, y + h / 2, 13, suit, color);
}

static void S_DrawRandom(Adafruit_GFX* gfx, gui_data_t* data) {
    char buf[4];
    const int16_t W = data->height, H = data->width, half = W / 2;
    // left half: two dice, and two cards held like a hand (the first shows its corner)
    S_DrawDie(gfx, 6, 14, 40, data->dice[0]);
    S_DrawDie(gfx, 6, H - 14 - 40, 40, data->dice[1]);
    // The second card ends 6 px before the divider and leaves a 28 px strip of the first card visible.
    const int16_t card_x = 52, strip_w = 28;
    const int16_t card_w = (half - 4) - (card_x + strip_w);
    S_DrawCard(gfx, card_x, 6, card_w, H - 12, data->cards[0], true);
    S_DrawCard(gfx, card_x + strip_w, 6, card_w, H - 12, data->cards[1], false);
    // right half: six numbers
    GFX_drawFastVLine(gfx, half + 2, 8, H - 16, GFX_RED);
    GFX_drawFastVLine(gfx, half + 3, 8, H - 16, GFX_RED);
    const int16_t col_w = (W - half - 4) / 2, row_h = H / 3;
    for (uint8_t i = 0; i < 6; i++) {
        int16_t cx = half + 4 + col_w / 2 + (i % 2) * col_w, cy = row_h / 2 + (i / 2) * row_h;
        snprintf(buf, sizeof(buf), "%02d", data->numbers[i] % 100);
        S_TextCentered(gfx, cx, cy + 12, font_ui_b32, GFX_BLACK, buf);
    }
}
#endif
/* ========================================================================
 * JSON-driven clock face (MODE_CUSTOM)
 * ======================================================================== */

#define CUSTOM_ITEM_TIME     1   // HH:MM 7-segment clock
#define CUSTOM_ITEM_DATE     4   // date line
#define CUSTOM_ITEM_WEEKDAY  5   // weekday line
#define CUSTOM_ITEM_LUNAR    6   // lunar date line
#define CUSTOM_ITEM_YEAR     7   // stem/branch/zodiac year
#define CUSTOM_ITEM_BATTERY 10   // battery + voltage
#define CUSTOM_ITEM_JIEQI   11   // solar term countdown
#define CUSTOM_ITEM_TEXT    12   // static text label (utext + ufont)
#define CUSTOM_ITEM_QUOTE   13   // quote text
// Small-panel calendar draw items (mirror S_DrawCalendar's modular helpers)
#define CUSTOM_ITEM_CAL_TODAY_MARKER  14   // today's red circle marker
#define CUSTOM_ITEM_CAL_WEEK_HEADER   15   // weekday header row
#define CUSTOM_ITEM_CAL_DAYS          16   // day-number grid
#define CUSTOM_ITEM_CAL_NEXT_HOLIDAY  17   // next-holiday line under grid
#define CUSTOM_ITEM_CAL_INFO_LINES    18   // info-panel divider lines
#define CUSTOM_ITEM_CAL_BATTERY       19   // battery + voltage (+ temperature)
#define CUSTOM_ITEM_CAL_YEAR          20   // year (+ lunar stem/branch/zodiac)
#define CUSTOM_ITEM_CAL_MONTH         21   // month (+ lunar month/date)
#define CUSTOM_ITEM_CAL_WEEK_NUMBER   22   // week number + device id / holiday

/* Forward declarations for modular components used by the JSON renderer. */
static void Comp_Text(Adafruit_GFX* gfx, int16_t x, int16_t y, uint8_t align, const uint8_t* font,
                      uint16_t color, const char* text);
static void Comp_Time7Seg(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, bool twelve,
                          int16_t cS, uint16_t nD);
static void Comp_AMPM(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, const uint8_t* font);
static void Comp_Battery(Adafruit_GFX* gfx, int16_t x, int16_t y, uint8_t iw, uint16_t voltage);
static void Comp_Temperature(Adafruit_GFX* gfx, int16_t x, int16_t y, int8_t temp);
static void Comp_WeekdayLunar(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm,
                              struct Lunar_Date* Lunar, gui_data_t* data, const uint8_t* font);
static void Comp_LunarYear(Adafruit_GFX* gfx, int16_t x, int16_t y, struct Lunar_Date* Lunar,
                           gui_data_t* data, const uint8_t* font);
static void Comp_Jieqi(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, gui_data_t* data,
                       const char* shortssid);

/* JSON parser types and accessors are defined later in the file (after the modular components).
 * Forward declarations for the modular components used by the JSON renderer are below. */
static void Comp_Text(Adafruit_GFX* gfx, int16_t x, int16_t y, uint8_t align, const uint8_t* font,
                      uint16_t color, const char* text);
static void Comp_Time7Seg(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, bool twelve,
                          int16_t cS, uint16_t nD);
static void Comp_AMPM(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, const uint8_t* font);
static void Comp_Battery(Adafruit_GFX* gfx, int16_t x, int16_t y, uint8_t iw, uint16_t voltage);
static void Comp_Temperature(Adafruit_GFX* gfx, int16_t x, int16_t y, int8_t temp);
static void Comp_WeekdayLunar(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm,
                              struct Lunar_Date* Lunar, gui_data_t* data, const uint8_t* font);
static void Comp_LunarYear(Adafruit_GFX* gfx, int16_t x, int16_t y, struct Lunar_Date* Lunar,
                           gui_data_t* data, const uint8_t* font);
static void Comp_Jieqi(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, gui_data_t* data,
                       const char* shortssid);

/* Minimal JSON parser types and primitives. */
typedef enum { JV_NULL, JV_FALSE, JV_TRUE, JV_NUM, JV_STR, JV_ARR, JV_OBJ } jvtype_t;
typedef struct jv {
    jvtype_t type;
    double num;
    char* str;
    struct { struct jv* items; size_t n; } a;
    struct { char** keys; struct jv* vals; size_t n; } o;
} jv_t;
typedef struct { const char* p; } jp_t;

static void jp_skip_ws(jp_t* p) {
    while (*p->p && (*p->p == ' ' || *p->p == '\t' || *p->p == '\n' || *p->p == '\r')) p->p++;
}

static int jp_peek(jp_t* p) { jp_skip_ws(p); return (unsigned char)*p->p; }
static void jp_consume(jp_t* p) { if (*p->p) p->p++; }

static char* json_read_string(jp_t* p) {
    jp_consume(p);
    size_t cap = 64, len = 0;
    char* s = (char*)malloc(cap);
    if (!s) return NULL;
    while (*p->p && *p->p != '"') {
        if (len + 1 >= cap) {
            cap *= 2;
            char* ns = (char*)realloc(s, cap);
            if (!ns) { free(s); return NULL; }
            s = ns;
        }
        if (*p->p == '\\') {
            jp_consume(p);
            switch (*p->p) {
                case '"': s[len++] = '"'; break;
                case '\\': s[len++] = '\\'; break;
                case '/': s[len++] = '/'; break;
                case 'b': s[len++] = '\b'; break;
                case 'f': s[len++] = '\f'; break;
                case 'n': s[len++] = '\n'; break;
                case 'r': s[len++] = '\r'; break;
                case 't': s[len++] = '\t'; break;
                default: s[len++] = *p->p; break;
            }
        } else {
            s[len++] = *p->p;
        }
        jp_consume(p);
    }
    s[len] = '\0';
    if (*p->p == '"') jp_consume(p);
    return s;
}

static double json_read_num(jp_t* p) {
    const char* start = p->p;
    while (*p->p && (strchr("-+0123456789.eE", *p->p) != NULL)) jp_consume(p);
    char* end = NULL;
    double v = strtod(start, &end);
    p->p = end;
    return v;
}

static jv_t jv_make_null(void) {
    jv_t v;
    v.type = JV_NULL;
    v.num = 0;
    v.str = NULL;
    v.a.items = NULL;
    v.a.n = 0;
    v.o.keys = NULL;
    v.o.vals = NULL;
    v.o.n = 0;
    return v;
}

static jv_t json_parse_value(jp_t* p);
static jv_t json_parse(const char* text);
static const char* jv_get_str(jv_t* v, const char* key);
static double jv_get_num(jv_t* v, const char* key, double def);
static int jv_get_bool(jv_t* v, const char* key, int def);
static size_t jv_arr_len(jv_t* v);
static jv_t* jv_arr_get(jv_t* v, size_t i);
static void jv_free(jv_t* v);
static char* load_file_text(const char* path);
static const uint8_t* json_font(const char* name);

// Forward declarations for small-panel calendar draw items used in custom_draw_item
static void Comp_CalendarTodayMarker(Adafruit_GFX* gfx, tm_t* tm, gui_data_t* data);
static void Comp_CalendarWeekHeader(Adafruit_GFX* gfx, gui_data_t* data);
static void Comp_CalendarDays(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data);
static void Comp_CalendarNextHoliday(Adafruit_GFX* gfx, gui_data_t* data, tm_t* tm);
static void Comp_CalendarInfoPanelLines(Adafruit_GFX* gfx, gui_data_t* data);
static void Comp_CalendarBattery(Adafruit_GFX* gfx, gui_data_t* data);
static void Comp_CalendarYear(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data);
static void Comp_CalendarMonth(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data);
static void Comp_CalendarWeekNumber(Adafruit_GFX* gfx, tm_t* tm, gui_data_t* data);

static void custom_draw_item(Adafruit_GFX* gfx, jv_t* it, tm_t* tm, struct Lunar_Date* Lunar,
                             gui_data_t* data, const char* shortssid) {
    if (!it || it->type != JV_OBJ) return;
    if (!jv_get_bool(it, "visible", 1)) return;

    int type = (int)jv_get_num(it, "type", 0);
    int16_t x = (int16_t)jv_get_num(it, "x", 0);
    int16_t y = (int16_t)jv_get_num(it, "y", 0);
    uint8_t align = (uint8_t)jv_get_num(it, "align", 0);
    const char* utext = jv_get_str(it, "utext");
    const char* ufont = jv_get_str(it, "ufont");
    const uint8_t* font = json_font(ufont);
    int16_t p1 = (int16_t)jv_get_num(it, "p1", 0);
    int16_t p2 = (int16_t)jv_get_num(it, "p2", 0);
    uint16_t color = GFX_BLACK;

    switch (type) {
        case CUSTOM_ITEM_TEXT:
        case CUSTOM_ITEM_QUOTE:
            Comp_Text(gfx, x, y, align, font, color, utext ? utext : "");
            break;

        case CUSTOM_ITEM_TIME: {
            int16_t cS = p1 > 0 ? p1 : 4;
            Comp_Time7Seg(gfx, x, y, tm, true, cS, 2);
            if (jv_get_bool(it, "showAP", 0)) {
                int16_t nD = 2;
                int16_t tw = 2 * (nD * (11 * cS + 2) - 2 * cS) + 4 * cS;
                Comp_AMPM(gfx, x + tw + 2 * cS, y + 20 * cS + 4, tm, font);
            }
            break;
        }

        case CUSTOM_ITEM_DATE: {
            char buf[24];
            if (data->lang == GUI_LANG_VI)
                snprintf(buf, sizeof(buf), "%02d/%02d/%d", tm->tm_mday, tm->tm_mon + 1, tm->tm_year + YEAR0);
            else if (data->lang == GUI_LANG_EN)
                snprintf(buf, sizeof(buf), "%s %d, %d", S_Month[tm->tm_mon], tm->tm_mday, tm->tm_year + YEAR0);
            else
                snprintf(buf, sizeof(buf), "%d-%02d-%02d", tm->tm_year + YEAR0, tm->tm_mon + 1, tm->tm_mday);
            Comp_Text(gfx, x, y, align, font, color, buf);
            break;
        }

        case CUSTOM_ITEM_WEEKDAY: {
            GFX_setFont(gfx, font);
            GFX_setFontMode(gfx, 1);
            GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
            GFX_setCursor(gfx, x, y);
            if (data->lang == GUI_LANG_VI)
                GFX_printf(gfx, "%s", L_Wday(data, tm->tm_wday));
            else if (data->lang == GUI_LANG_EN)
                GFX_printf(gfx, "%s", L_Wday(data, tm->tm_wday));
            else
                GFX_printf(gfx, "星期%s", Lunar_DayString[tm->tm_wday]);
            break;
        }

        case CUSTOM_ITEM_LUNAR: {
            GFX_setFont(gfx, font);
            GFX_setFontMode(gfx, 1);
            GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
            GFX_setCursor(gfx, x, y);
            GFX_printf(gfx, "%s%s%s", Lunar_MonthLeapString[Lunar->IsLeap],
                       Lunar_MonthString[Lunar->Month], Lunar_DateString[Lunar->Date]);
            break;
        }

        case CUSTOM_ITEM_YEAR:
            Comp_LunarYear(gfx, x, y, Lunar, data, font);
            break;

        case CUSTOM_ITEM_BATTERY:
            Comp_Battery(gfx, x, y, (uint8_t)(p1 > 0 ? p1 : 20), data->voltage);
            if (data->temperature > -40 && data->temperature < 85)
                Comp_Temperature(gfx, x - 30, y, data->temperature);
            break;

        case CUSTOM_ITEM_JIEQI:
            Comp_Jieqi(gfx, x, y, tm, data, shortssid);
            break;

        case CUSTOM_ITEM_CAL_TODAY_MARKER:
            Comp_CalendarTodayMarker(gfx, tm, data);
            break;
        case CUSTOM_ITEM_CAL_WEEK_HEADER:
            Comp_CalendarWeekHeader(gfx, data);
            break;
        case CUSTOM_ITEM_CAL_DAYS:
            Comp_CalendarDays(gfx, tm, Lunar, data);
            break;
        case CUSTOM_ITEM_CAL_NEXT_HOLIDAY:
            Comp_CalendarNextHoliday(gfx, data, tm);
            break;
        case CUSTOM_ITEM_CAL_INFO_LINES:
            Comp_CalendarInfoPanelLines(gfx, data);
            break;
        case CUSTOM_ITEM_CAL_BATTERY:
            Comp_CalendarBattery(gfx, data);
            break;
        case CUSTOM_ITEM_CAL_YEAR:
            Comp_CalendarYear(gfx, tm, Lunar, data);
            break;
        case CUSTOM_ITEM_CAL_MONTH:
            Comp_CalendarMonth(gfx, tm, Lunar, data);
            break;
        case CUSTOM_ITEM_CAL_WEEK_NUMBER:
            Comp_CalendarWeekNumber(gfx, tm, data);
            break;

        default:
            break;
    }
}

static void DrawCustomClock(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    static jv_t layout;
    static int loaded = 0;
    if (!loaded) {
        char* text = load_file_text("clock_custom.json");
        if (text) {
            layout = json_parse(text);
            free(text);
        }
        loaded = 1;
    }
    if (layout.type != JV_OBJ) return;

    jv_t* items = NULL;
    for (size_t i = 0; i < layout.o.n; i++) {
        if (strcmp(layout.o.keys[i], "items") == 0) { items = &layout.o.vals[i]; break; }
    }
    if (!items || items->type != JV_ARR) return;

    char shortssid[5] = {0};
    size_t len = strlen(data->ssid);
    if (len > 4) {
        memcpy(shortssid, data->ssid + len - 4, 4);
        shortssid[4] = '\0';
    }

    for (size_t i = 0; i < items->a.n; i++) {
        custom_draw_item(gfx, &items->a.items[i], tm, Lunar, data, shortssid);
    }
}

/* ========================================================================
 * Modular clock-face components (reusable by any face)
 * ======================================================================== */

// Draw a text label at (x, y) honoring alignment (0=left,1=center,2=right).
static void Comp_Text(Adafruit_GFX* gfx, int16_t x, int16_t y, uint8_t align, const uint8_t* font,
                      uint16_t color, const char* text) {
    if (!text) return;
    GFX_setFont(gfx, font);
    GFX_setFontMode(gfx, 1);
    GFX_setTextColor(gfx, color, GFX_WHITE);
    int16_t w = GFX_getUTF8Width(gfx, text);
    int16_t dx = x;
    if (align == 1) dx = x - w / 2;
    else if (align == 2) dx = x - w;
    GFX_setCursor(gfx, dx, y);
    GFX_printf(gfx, "%s", text);
}

// Draw time as HH:MM using 7-segment digits.
static void Comp_Time7Seg(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, bool twelve,
                          int16_t cS, uint16_t nD) {
    Draw7Number(gfx, ClockHour(tm, twelve), x, y, cS, GFX_BLACK, GFX_WHITE, nD);
    x += (nD * (11 * cS + 2) - 2 * cS) + 2 * cS;
    GFX_fillRect(gfx, x, y + 4.5 * cS + 1, 2 * cS, 2 * cS, GFX_BLACK);
    GFX_fillRect(gfx, x, y + 13.5 * cS + 3, 2 * cS, 2 * cS, GFX_BLACK);
    x += 4 * cS;
    Draw7Number(gfx, tm->tm_min, x, y, cS, GFX_BLACK, GFX_WHITE, nD);
}

// Draw AM/PM label.
static void Comp_AMPM(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, const uint8_t* font) {
    GFX_setFont(gfx, font);
    GFX_setFontMode(gfx, 1);
    GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
    GFX_setCursor(gfx, x, y);
    GFX_printf(gfx, "%s", tm->tm_hour >= 12 ? "PM" : "AM");
}

// Draw battery using VN-213 style.
static void Comp_Battery(Adafruit_GFX* gfx, int16_t x, int16_t y, uint8_t iw, uint16_t voltage) {
    DrawBattery(gfx, x, y, iw, voltage);
}

// Draw temperature.
static void Comp_Temperature(Adafruit_GFX* gfx, int16_t x, int16_t y, int8_t temp) {
    LegacyDrawTemperature(gfx, x, y, temp);
}

// Draw weekday + lunar date line.
static void Comp_WeekdayLunar(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, struct Lunar_Date* Lunar,
                              gui_data_t* data, const uint8_t* font) {
    GFX_setFont(gfx, font);
    GFX_setFontMode(gfx, 1);
    GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
    GFX_setCursor(gfx, x, y);
    if (data->lang == GUI_LANG_VI)
        GFX_printf(gfx, "%s %s%s%s", L_Wday(data, tm->tm_wday), Lunar_MonthLeapString[Lunar->IsLeap],
                   Lunar_MonthString[Lunar->Month], Lunar_DateString[Lunar->Date]);
    else if (data->lang == GUI_LANG_EN)
        GFX_printf(gfx, "%s %s%s%s", L_Wday(data, tm->tm_wday), Lunar_MonthLeapString[Lunar->IsLeap],
                   Lunar_MonthString[Lunar->Month], Lunar_DateString[Lunar->Date]);
    else
        GFX_printf(gfx, "星期%s %s%s%s", Lunar_DayString[tm->tm_wday], Lunar_MonthLeapString[Lunar->IsLeap],
                   Lunar_MonthString[Lunar->Month], Lunar_DateString[Lunar->Date]);
}

// Draw lunar year (stem/branch/zodiac).
static void Comp_LunarYear(Adafruit_GFX* gfx, int16_t x, int16_t y, struct Lunar_Date* Lunar,
                           gui_data_t* data, const uint8_t* font) {
    GFX_setFont(gfx, font);
    GFX_setFontMode(gfx, 1);
    GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
    GFX_setCursor(gfx, x, y);
    if (data->lang == GUI_LANG_VI)
        GFX_printf(gfx, "Năm %s %s", S_Stem[LUNAR_GetStem(Lunar)], S_Branch[LUNAR_GetBranch(Lunar)]);
    else if (data->lang == GUI_LANG_EN)
        GFX_printf(gfx, "%s %s", S_Stem[LUNAR_GetStem(Lunar)], S_Branch[LUNAR_GetBranch(Lunar)]);
    else
        GFX_printf(gfx, "%s%s%s年", Lunar_StemStrig[LUNAR_GetStem(Lunar)],
                   Lunar_BranchStrig[LUNAR_GetBranch(Lunar)], Lunar_ZodiacString[LUNAR_GetZodiac(Lunar)]);
}

// Draw jieqi / solar-term countdown.
static void Comp_Jieqi(Adafruit_GFX* gfx, int16_t x, int16_t y, tm_t* tm, gui_data_t* data,
                       const char* shortssid) {
    uint8_t day = 0;
    uint8_t JQday = GetJieQiStr(tm->tm_year + YEAR0, tm->tm_mon + 1, tm->tm_mday, &day);
    GFX_setFont(gfx, u8g2_font_wqy12_t_lunar);
    GFX_setFontMode(gfx, 1);
    GFX_setCursor(gfx, x, y);
    if (day == 0) {
        GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
        GFX_printf(gfx, "%s", JieQiStr[JQday % 24]);
    } else {
        if (data->lang == GUI_LANG_VI) {
            GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
            GFX_printf(gfx, "còn %d ngày [%s]", day, shortssid);
        } else if (data->lang == GUI_LANG_EN) {
            GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
            GFX_printf(gfx, "%d days [%s]", day, shortssid);
        } else {
            GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
            GFX_printf(gfx, "离");
            GFX_setTextColor(gfx, GFX_RED, GFX_WHITE);
            GFX_printf(gfx, "%s", JieQiStr[JQday % 24]);
            GFX_setTextColor(gfx, GFX_BLACK, GFX_WHITE);
            char buf[15];
            snprintf(buf, sizeof(buf), "还有%d天", day);
            GFX_printf(gfx, "%s", buf);
        }
    }
}

// Shared buffer for today's holiday name between Comp_CalendarDays and Comp_CalendarWeekNumber
static char g_calendar_today_holiday[24] = {0};

// --- Small-panel calendar component functions (mirror S_DrawCalendar draw items) ---

static void Comp_CalendarTodayMarker(Adafruit_GFX* gfx, tm_t* tm, gui_data_t* data) {
    const int16_t col_w = 24, col_x = 2;
    uint16_t year = tm->tm_year + YEAR0;
    uint8_t month = tm->tm_mon + 1;
    uint8_t first_wday = get_first_day_week(year, month);
    uint8_t offset = (first_wday - data->week_start + 7) % 7;
    uint8_t days = thisMonthMaxDays(year, month);
    bool six_rows = offset + days > 35;
    const int16_t row_h = six_rows ? 15 : 18, row_cy = six_rows ? 24 : 25;
    S_DrawCalendarTodayMarker(gfx, tm, col_x, col_w, row_cy, row_h, offset, six_rows);
}

static void Comp_CalendarWeekHeader(Adafruit_GFX* gfx, gui_data_t* data) {
    const int16_t grid_w = 172, col_w = 24, col_x = 2, head_h = 16;
    bool zh = IS_ZH(data);
    S_DrawCalendarWeekHeader(gfx, data, col_x, col_w, grid_w, head_h, zh);
}

static void Comp_CalendarDays(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    const int16_t col_w = 24, col_x = 2;
    uint16_t year = tm->tm_year + YEAR0;
    uint8_t month = tm->tm_mon + 1;
    uint8_t first_wday = get_first_day_week(year, month);
    uint8_t offset = (first_wday - data->week_start + 7) % 7;
    uint8_t days = thisMonthMaxDays(year, month);
    bool six_rows = offset + days > 35;
    const int16_t row_h = six_rows ? 15 : 18, row_cy = six_rows ? 24 : 25;
    S_DrawCalendarDays(gfx, tm, Lunar, data, year, month,
                       col_x, col_w, row_cy, row_h, offset, first_wday, days, g_calendar_today_holiday);
}

static void Comp_CalendarNextHoliday(Adafruit_GFX* gfx, gui_data_t* data, tm_t* tm) {
    const int16_t grid_w = 172;
    uint16_t year = tm->tm_year + YEAR0;
    uint8_t month = tm->tm_mon + 1;
    bool zh = IS_ZH(data);
    const uint8_t* info_font = zh ? u8g2_font_wqy9_t_lunar : font_ui_r13;
    S_DrawCalendarNextHoliday(gfx, data, year, month, tm, grid_w, info_font);
}

static void Comp_CalendarInfoPanelLines(Adafruit_GFX* gfx, gui_data_t* data) {
    const int16_t grid_w = 172;
    const int16_t W = data->height;
    S_DrawCalendarInfoPanelLines(gfx, data, grid_w, W);
}

static void Comp_CalendarBattery(Adafruit_GFX* gfx, gui_data_t* data) {
    const int16_t grid_w = 172;
    const int16_t W = data->height;
    char buf[24];
    S_DrawCalendarBattery(gfx, data, W, grid_w, buf);
}

static void Comp_CalendarYear(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    const int16_t grid_w = 172;
    const int16_t W = data->height;
    const int16_t panel_cx = (grid_w + data->height) / 2;
    uint16_t year = tm->tm_year + YEAR0;
    bool zh = IS_ZH(data);
    const uint8_t* info_font = zh ? u8g2_font_wqy9_t_lunar : font_ui_r13;
    char buf[24];
    S_DrawCalendarYear(gfx, data, Lunar, panel_cx, zh, info_font, W, grid_w, year, buf);
}

static void Comp_CalendarMonth(Adafruit_GFX* gfx, tm_t* tm, struct Lunar_Date* Lunar, gui_data_t* data) {
    const int16_t grid_w = 172;
    const int16_t W = data->height;
    const int16_t panel_cx = (grid_w + data->height) / 2;
    uint8_t month = tm->tm_mon + 1;
    bool zh = IS_ZH(data);
    const uint8_t* info_font = zh ? u8g2_font_wqy9_t_lunar : font_ui_r13;
    int16_t month_y = data->lunar ? 72 : 81;
    char buf[24];
    S_DrawCalendarMonth(gfx, data, Lunar, panel_cx, zh, info_font, W, grid_w, month, month_y, buf);
}

static void Comp_CalendarWeekNumber(Adafruit_GFX* gfx, tm_t* tm, gui_data_t* data) {
    const int16_t panel_cx = (172 + data->height) / 2;
    bool zh = IS_ZH(data);
    const uint8_t* info_font = zh ? u8g2_font_wqy9_t_lunar : font_ui_r13;
    char buf[24];
    S_DrawCalendarWeekNumber(gfx, data, zh, tm, panel_cx, info_font, buf, g_calendar_today_holiday);
}

static jv_t json_parse_value(jp_t* p) {
    jp_skip_ws(p);
    int c = (unsigned char)*p->p;
    jv_t v = jv_make_null();
    if (c == '{') {
        v.type = JV_OBJ;
        jp_consume(p);
        jp_skip_ws(p);
        if (jp_peek(p) == '}') { jp_consume(p); return v; }
        while (1) {
            jp_skip_ws(p);
            char* key = json_read_string(p);
            jp_skip_ws(p);
            if (jp_peek(p) == ':') jp_consume(p);
            jv_t val = json_parse_value(p);
            size_t n = v.o.n;
            char** nk = (char**)realloc(v.o.keys, (n + 1) * sizeof(char*));
            jv_t* nv = (jv_t*)realloc(v.o.vals, (n + 1) * sizeof(jv_t));
            if (!nk || !nv) { free(key); return v; }
            v.o.keys = nk; v.o.vals = nv;
            v.o.keys[n] = key; v.o.vals[n] = val; v.o.n = n + 1;
            jp_skip_ws(p);
            if (jp_peek(p) == ',') { jp_consume(p); continue; }
            if (jp_peek(p) == '}') { jp_consume(p); break; }
            break;
        }
        return v;
    }
    if (c == '[') {
        v.type = JV_ARR;
        jp_consume(p);
        jp_skip_ws(p);
        if (jp_peek(p) == ']') { jp_consume(p); return v; }
        while (1) {
            jv_t val = json_parse_value(p);
            size_t n = v.a.n;
            jv_t* ni = (jv_t*)realloc(v.a.items, (n + 1) * sizeof(jv_t));
            if (!ni) return v;
            v.a.items = ni; v.a.items[n] = val; v.a.n = n + 1;
            jp_skip_ws(p);
            if (jp_peek(p) == ',') { jp_consume(p); continue; }
            if (jp_peek(p) == ']') { jp_consume(p); break; }
            break;
        }
        return v;
    }
    if (c == '"') { v.type = JV_STR; v.str = json_read_string(p); return v; }
    if (c == 't') { v.type = JV_TRUE; for (int i = 0; i < 4; i++) jp_consume(p); return v; }
    if (c == 'f') { v.type = JV_FALSE; for (int i = 0; i < 5; i++) jp_consume(p); return v; }
    if (c == 'n') { for (int i = 0; i < 4; i++) jp_consume(p); return v; }
    v.type = JV_NUM;
    v.num = json_read_num(p);
    return v;
}

static jv_t json_parse(const char* text) {
    jp_t p; p.p = text;
    return json_parse_value(&p);
}

static const char* jv_get_str(jv_t* v, const char* key) {
    if (!v || v->type != JV_OBJ) return NULL;
    for (size_t i = 0; i < v->o.n; i++)
        if (strcmp(v->o.keys[i], key) == 0) {
            jv_t* val = &v->o.vals[i];
            if (val->type == JV_STR) return val->str;
        }
    return NULL;
}

static double jv_get_num(jv_t* v, const char* key, double def) {
    if (!v || v->type != JV_OBJ) return def;
    for (size_t i = 0; i < v->o.n; i++)
        if (strcmp(v->o.keys[i], key) == 0) {
            jv_t* val = &v->o.vals[i];
            if (val->type == JV_NUM) return val->num;
        }
    return def;
}

static int jv_get_bool(jv_t* v, const char* key, int def) {
    if (!v || v->type != JV_OBJ) return def;
    for (size_t i = 0; i < v->o.n; i++)
        if (strcmp(v->o.keys[i], key) == 0) {
            jv_t* val = &v->o.vals[i];
            if (val->type == JV_TRUE) return 1;
            if (val->type == JV_FALSE) return 0;
        }
    return def;
}

static size_t jv_arr_len(jv_t* v) { return v && v->type == JV_ARR ? v->a.n : 0; }
static jv_t* jv_arr_get(jv_t* v, size_t i) {
    return v && v->type == JV_ARR && i < v->a.n ? &v->a.items[i] : NULL;
}

static void jv_free(jv_t* v) {
    if (!v) return;
    if (v->type == JV_STR) { free(v->str); v->str = NULL; }
    else if (v->type == JV_ARR) {
        for (size_t i = 0; i < v->a.n; i++) jv_free(&v->a.items[i]);
        free(v->a.items);
    }
    else if (v->type == JV_OBJ) {
        for (size_t i = 0; i < v->o.n; i++) { free(v->o.keys[i]); jv_free(&v->o.vals[i]); }
        free(v->o.keys); free(v->o.vals);
    }
}

static char* load_file_text(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); return NULL; }
    char* buf = (char*)malloc(n + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t rd = fread(buf, 1, n, f);
    buf[rd] = '\0';
    fclose(f);
    return buf;
}

static const uint8_t* json_font(const char* name) {
    if (!name) return font_ui_r13;
    if (strcmp(name, "r9") == 0 || strcmp(name, "r13") == 0) return font_ui_r13;
    if (strcmp(name, "r14") == 0) return font_ui_r14;
    if (strcmp(name, "b12") == 0 || strcmp(name, "b16") == 0) return font_ui_b16;
    if (strcmp(name, "b20") == 0) return font_ui_b20;
    if (strcmp(name, "b22") == 0) return font_ui_b22;
    if (strcmp(name, "b32") == 0) return font_ui_b32;
    if (strcmp(name, "digits") == 0) return font_ui_digits;
    if (strcmp(name, "helvB14") == 0) return u8g2_font_helvB14_tn;
    if (strcmp(name, "helvB18") == 0) return u8g2_font_helvB18_tn;
    if (strcmp(name, "wqy9") == 0) return u8g2_font_wqy9_t_lunar;
    if (strcmp(name, "wqy12") == 0) return u8g2_font_wqy12_t_lunar;
    return font_ui_r13;
}

static void S_DrawTimeSyncTip(Adafruit_GFX* gfx) {
    const char* title = "SYNC TIME!";
    GFX_setFont(gfx, font_ui_r14);
    int16_t w = GFX_getUTF8Width(gfx, title) + 16, h = 24;
    int16_t x = (gfx->_width - w) / 2, y = (gfx->_height - h) / 2;
    GFX_fillRect(gfx, x, y, w, h, GFX_WHITE);
    GFX_drawRoundRect(gfx, x, y, w, h, 5, GFX_BLACK);
    S_Text(gfx, x + 8, y + 17, font_ui_r14, GFX_RED, title);
}

void DrawGUI(gui_data_t* data, buffer_callback callback, void* callback_data) {
    if (data->week_start > 6) data->week_start = 0;
#ifdef GUI_NO_ZH
    if (data->lang == GUI_LANG_ZH) data->lang = GUI_LANG_EN;
#endif
#ifdef GUI_NO_VI
    if (data->lang == GUI_LANG_VI) data->lang = GUI_LANG_ZH;  // also the default of a new tag
#endif
#ifdef GUI_NO_EN  // Chinese only: the fonts hold no Latin text
    data->lang = GUI_LANG_ZH;
#endif

    tm_t tm = {0};
    struct Lunar_Date Lunar;

    transformTime(data->timestamp, &tm);

    Adafruit_GFX gfx;
    int16_t ph = (__HEAP_SIZE - 512) / (data->width / 8);

    if (data->color == 2)
        GFX_begin_3c(&gfx, data->width, data->height, ph);
    else if (data->color == 3)
        GFX_begin_4c(&gfx, data->width, data->height, ph);
    else
        GFX_begin(&gfx, data->width, data->height, ph);

    bool small = small_layout(data);
    // Vietnamese uses the Vietnamese lunar calendar (UTC+7); the other languages the Chinese one (UTC+8).
    LUNAR_SetCalendar(small && IS_VI(data));
    if (small) {
        // The panel is portrait; the calendar is drawn landscape.
        // MODE_CUSTOM draws the same S_DrawCalendar face, so it needs landscape too.
        if (data->mode == MODE_CALENDAR || data->mode == MODE_CALENDAR_LUNAR || data->mode == MODE_CLOCK_12H || data->mode == MODE_CUSTOM || data->mode == MODE_RANDOM)
            GFX_setRotation(&gfx, data->flip ? GFX_ROTATE_90 : GFX_ROTATE_270);
        else
            GFX_setRotation(&gfx, data->flip ? GFX_ROTATE_180 : GFX_ROTATE_0);
    }

    GFX_firstPage(&gfx);
    do {
        GFX_fillScreen(&gfx, GFX_WHITE);

        LUNAR_SolarToLunar(&Lunar, tm.tm_year + YEAR0, tm.tm_mon + 1, tm.tm_mday);

        if (small) {
            if (data->mode == MODE_CALENDAR)
                S_DrawCalendar(&gfx, &tm, &Lunar, data);
            else if (data->mode == MODE_CALENDAR_LUNAR)
                S_DrawCalendarLunar(&gfx, &tm, &Lunar, data);
            else if (data->mode == MODE_CLOCK)
                S_DrawClock(&gfx, &tm, data);
            else if (data->mode == MODE_CLOCK_12H)
                S_DrawClock12H(&gfx, &tm, &Lunar, data);
#ifndef GUI_NO_RANDOM
            else if (data->mode == MODE_RANDOM)
                S_DrawRandom(&gfx, data);
            else if (data->mode == MODE_CUSTOM)
                DrawCustomClock(&gfx, &tm, &Lunar, data);
#endif
            if ((data->mode == MODE_CALENDAR || data->mode == MODE_CALENDAR_LUNAR || data->mode == MODE_CLOCK || data->mode == MODE_CLOCK_12H) &&
                tm.tm_year + YEAR0 == 2025 && tm.tm_mon + 1 == 1)
                S_DrawTimeSyncTip(&gfx);
            continue;
        }

        switch (data->mode) {
            case MODE_CALENDAR:
                DrawCalendar(&gfx, &tm, &Lunar, data);
                break;
            case MODE_CALENDAR_LUNAR:
                DrawCalendarLunar(&gfx, &tm, &Lunar, data);
                break;
            case MODE_CLOCK:
                DrawClock(&gfx, &tm, &Lunar, data);
                break;
            case MODE_CLOCK_12H:
                DrawClock12H(&gfx, &tm, &Lunar, data);
                break;
            case MODE_CUSTOM:
                DrawCustomClock(&gfx, &tm, &Lunar, data);
                break;
            default:
                break;
        }
        if ((data->mode == MODE_CALENDAR || data->mode == MODE_CALENDAR_LUNAR || data->mode == MODE_CLOCK || data->mode == MODE_CLOCK_12H) &&
            (tm.tm_year + YEAR0 == 2025 && tm.tm_mon + 1 == 1)) {
            DrawTimeSyncTip(&gfx, data);
        }
    } while (GFX_nextPage(&gfx, callback, callback_data));

    GFX_end(&gfx);
}
