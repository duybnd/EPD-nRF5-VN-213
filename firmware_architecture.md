# EPD-nRF5 Firmware — Architecture Diagram

> Reviewed folder: `firmware/` (nRF51/nRF52 e-paper tag firmware, Nordic nRF5 SDK, SoftDevice S112 / legacy S110-S132).
> Everything is controlled over Bluetooth Low Energy from a browser; no app, no cable.

---

## 1. High-level system architecture (layers)

```mermaid
flowchart TD
    Phone[Browser / Web Bluetooth page]
    Phone -->|BLE GATT notifications + writes| SVC[EPD Service<br/>EPD_service.c/.h]
    Phone -.->|OTA DFU| DFU[Buttonless DFU Service<br/>ble_dfu]

    subgraph APP [Application — main.c / main.h]
        MAIN[main()<br/>init → main loop]
        CLK[Clock timer 1 s<br/>m_timestamp++]
        WDT[Watchdog<br/>app_feed_wdt]
        WK[Wakeup pin GPIOTE<br/>gpiote_evt_handler]
        PM[nrf_pwr_mgmt<br/>sleep_mode_enter / sysoff]
        MAIN --> CLK
        MAIN --> WDT
        MAIN --> WK
        MAIN --> PM
    end

    subgraph SD [SoftDevice / nRF5 SDK 17.1.0 (S112) — also legacy SDK 12.3.0]
        STACK[BLE stack: GAP / GATT / ADV / conn_params]
        SCHED[app_scheduler<br/>epd_gui_update event]
        TIMER[app_timer<br/>clock timer]
    end
    APP -.->|ble_evt / sys_evt| STACK
    MAIN --> SCHED
    MAIN --> TIMER

    subgraph EPD [EPD driver layer — EPD/]
        SVC2[ble_epd_t<br/>config + conn_handle]
        CMD[Command dispatcher<br/>epd_service_on_write<br/>EPD_CMD_*]
        TIMER2[ble_epd_on_timer<br/>→ sched epd_gui_update]
        GUIUPDATE[epd_gui_update<br/>build gui_data_t → DrawGUI]
        DRV[epd_driver_t function table<br/>init / clear / write_image /<br/>write_ram / refresh / sleep /<br/>write_prev / write_next / refresh_partial]
        GPIO[GPIO + SPI + SAADC/ADC<br/>EPD_driver.c<br/>EPD_MOSI/SCLK/CS/DC/RST/BUSY/LED]
        MODEL[epd_model_t table<br/>SSD1680 / SSD1619 / SSD1677 /<br/>UC8176 / UC8159 / UC8179 /<br/>JD79668 / JD79665<br/>BW / BWR / BWRY]
        SVC2 --> CMD
        SVC2 --> TIMER2
        TIMER2 --> GUIUPDATE
        CMD --> DRV
        GUIUPDATE --> DRV
        DRV --> GPIO
        DRV --> MODEL
    end

    subgraph GUI [GUI layer — GUI/]
        GD[DrawGUI(gui_data_t, callback, user_data)<br/>GUI.c]
        GFX[Adafruit_GFX<br/>paged framebuffer + drawing primitives + u8g2 fonts]
        LUNAR[Lunar.c<br/>solar↔lunar, jieqi, festivals]
        FONTS[fonts.c / fonts_ui.c / u8g2_font.c<br/>embedded glyph data]
        GD --> GFX
        GD --> LUNAR
        GFX --> FONTS
    end

    GUIUPDATE -->|gui_data_t + write_image/write_prev/write_next| GD
    GFX -->|callback(black, color, x, y, w, h)| DRV
    DRV -->|SPI commands + data| PANEL[(E-paper panel<br/>128×250 / 400×300 / ...<br/>UC81xx / SSD16xx IC)]

## 2. Firmware startup & main loop (`main.c`)

```mermaid
flowchart TD
    START[Power-on / reset] --> MAIN[int main() — main.c]
    MAIN --> LOG[log_init() — NRF_LOG with timestamp callback]
    MAIN --> REAS[m_resetreas = NRF_POWER->RESETREAS<br/>log reset reason]
    REAS --> WDTI[nrf_drv_wdt_init + channel alloc + enable]
    WDTI --> TIMI[timers_init() — app_timer_create<br/>m_clock_timer_id (repeated, 1 s)]
    TIMI --> PMI[power_management_init()]
    PMI --> BSI[ble_stack_init()<br/>nrf_sdh_enable / softdevice_enable<br/>S112 or legacy path]
    BSI --> SCHI[scheduler_init() — app_sched]
    SCHI --> GAP[gap_params_init()<br/>device name "NRF_EPD_MAC", conn params]
    GAP --> OPT{S112?}
    OPT -->|yes| GATT[gatt_init() + ble_dfu_buttonless_async_svci_init]
    OPT -->|no| LEG[ble_options_set() + ble_dfu_init]
    GATT --> SVCI[services_init()<br/>ble_epd_init + ble_dfu_init]
    LEG --> SVCI
    SVCI --> ADVI[advertising_init() — custom UUID service<br/>adv data + scan response]
    ADVI --> CPI[conn_params_init()]
    CPI --> STARTS[application_timers_start() — start clock timer]
    STARTS --> ADVSTART[advertising_start() — BLE_ADV_MODE_FAST]
    ADVSTART --> LOOP[for(;;) {<br/> app_sched_execute();<br/> idle_state_handle(); }]
    LOOP --> IDLE[idle_state_handle()<br/>app_feed_wdt() +<br/>NRF_LOG_PROCESS() ? : nrf_pwr_mgmt_run()]
    IDLE --> LOOP

    subgraph Timers_and_ISRs [Interrupt / timer-driven (asynchronous)]
        CTH[clock_timer_timeout_handler — every 1 s<br/>m_timestamp++ → ble_epd_on_timer(&m_epd, ts, false)]
        WDTH[wdt_event_handler — watchdog timeout → log + reset]
        GPIOTEH[gpiote_evt_handler — wakeup pin toggled<br/>EPD_LED_BLINK + advertising_start()]
        BLE_DISP[ble_evt_dispatch / ble_evt_handler<br/>→ ble_epd_on_ble_evt, conn_params, advertising, dfu]
    end

    CTH -.->|schedules epd_gui_update| SCHI
    BLE_DISP -.->|on_write → epd_service_on_write| SVCI

## 3. BLE command → EPD service → driver → panel flow

```mermaid
flowchart TD
    Central[Phone / Web Bluetooth<br/>BLE GATT client]
    Central -->|write value_handle<br/>cmd byte + payload| EVT[BLE_GATTS_EVT_WRITE]
    EVT --> SVC[ble_epd_on_ble_evt / on_write]
    SVC --> DISP[epd_service_on_write(p_data, length)]

    subgraph Commands [EPD_CMD_* — epd_service.c]
        C1[EPD_CMD_SET_PINS — MOSI/SCLK/CS/DC/RST/BUSY/BS/EN]
        C2[EPD_CMD_INIT — epd_init(model_id)]
        C3[EPD_CMD_CLEAR — drv->clear]
        C4[EPD_CMD_SEND_COMMAND / SEND_DATA — raw SPI]
        C5[EPD_CMD_REFRESH — drv->refresh]
        C6[EPD_CMD_SLEEP — drv->sleep]
        C7[EPD_CMD_WRITE_IMAGE — RLE decompress → drv->write_ram]
        C8[EPD_CMD_SET_TIME — set_timestamp + mode switch]
        C9[EPD_CMD_SET_WEEK_START / SET_GUI / SET_CONFIG]
        C10[EPD_CMD_SYS_SLEEP / SYS_RESET / CFG_ERASE — system control]
    end
    DISP --> C1 & C2 & C3 & C4 & C5 & C6 & C7 & C8 & C9 & C10

    subgraph Timer & GUI update [ble_epd_on_timer → app_scheduler]
        TMR[ble_epd_on_timer(ts, force)<br/>calendar @ 00:00, clock @ each minute,<br/>random @ each hour]
        EV[app_sched_event_put → epd_gui_update]
        TMR --> EV
    end

    subgraph epd_gui_update [EPD_service.c — epd_gui_update]
        EGI1[EPD_GPIO_Init()]
        EGI2[epd_init(config.model_id)<br/>→ epd_model_t from model table]
        EGI3[Build gui_data_t:<br/>mode, color, W×H, ts, week_start,<br/>temperature (SAADC/ADC), voltage, ssid,<br/>lang/lunar/flip, dice/cards/numbers]
        EGI4{partial clock refresh?<br/>(mode CLOCK, !full, drv->refresh_partial,<br/>!top of hour, voltage known)}
        EGI4 -->|yes| PG1[DrawGUI(data, drv->write_prev, epd)<br/>ts-60]
        EGI4 -->|yes| PG2[DrawGUI(data, drv->write_next, epd)<br/>ts+60]
        EGI4 -->|yes| PG3[drv->refresh_partial()]
        EGI4 -->|no| FG1[DrawGUI(data, drv->write_image, epd)]
        EGI4 -->|no| FG2[drv->refresh()]
        EGI4 -->|no| FG3[drv->sleep(); delay(200 ms)]
        EGI4 -->|no| FG4[EPD_GPIO_Uninit()]
    end
    EV --> EGI1
    EGI1 --> EGI2 --> EGI3 --> EGI4

    subgraph Driver [EPD_driver.c + SSD16xx.c / UC81xx.c]
        GPIO[EPD_GPIO_Load/Init/Uninit — GPIOs]
        SPI[EPD_SPI_Write/Read via nrf_drv_spi]
        LL[EPD_WriteCmd/Data/ReadData,<br/>EPD_Reset, EPD_ReadBusy/WaitBusy,<br/>EPD_ReadVoltage (SAADC/ADC)]
        DT[epd_driver_t vtable:<br/>init / clear / write_image / write_ram /<br/>refresh [/ write_prev / write_next / refresh_partial] /<br/>sleep / read_temp / read_busy]
        MODELS[epd_model_t[] table (~16 entries):<br/>SSD1680 128×250, SSD1619/1677/1680,<br/>UC8176/8159/8179, JD79668/79665<br/>· BW / BWR / BWRY · UC81xx / SSD16xx IC]
        GPIO --> SPI --> LL --> DT
        DT --> MODELS
    end

    FG1 & FG2 & PG1 & PG2 & PG3 --> DT
    C5 --> DT
    C6 --> DT

## 4. GUI rendering pipeline (`DrawGUI` → `Adafruit_GFX` → callback → SPI)

```mermaid
flowchart TD
    Caller[Caller: epd_gui_update (firmware)  or  emulator.c / render_gui.c (host)]
    Caller -->|gui_data_t + buffer_callback| DG[DrawGUI(data, callback, user_data)<br/>GUI.c]

    DG -->|transformTime(ts) → tm| TM[struct tm year/mon/day/hour/min/sec/wday]
    DG -->|LUNAR_SolarToLunar → Lunar| LUNAR[struct Lunar_Date + stem/branch/zodiac]
    DG -->{small panel?<br/>(128×250)}
    DG --> GFXS[GFX_begin / begin_3c / begin_4c<br/>paged framebuffer from heap<br/>(__HEAP_SIZE − 512) / (W/8) per page]
    GFXS --> ROT[GFX_setRotation<br/>portrait / landscape / flip 180°]
    ROT --> FP[GFX_firstPage]

    subgraph Per-page loop [do … while GFX_nextPage]
        FP --> FILL[GFX_fillScreen(WHITE)]
        FILL --> DRAWFACE{data->mode dispatch}
        DRAWFACE -->|MODE_CALENDAR| S_CAL[S_DrawCalendar — grid + info panel]
        DRAWFACE -->|MODE_CALENDAR_LUNAR| S_CALLUNAR[S_DrawCalendarLunar / LegacyDrawCalendar]
        DRAWFACE -->|MODE_CLOCK| S_CLK[S_DrawClock — 7-seg time + battery]
        DRAWFACE -->|MODE_CLOCK_12H| S_CLK12[S_DrawClock12H / LegacyDrawClock]
        DRAWFACE -->|MODE_RANDOM| S_RND[S_DrawRandom — dice + cards + numbers]
        DRAWFACE -->|MODE_CUSTOM| S_CUSTOM[DrawCustomClock — JSON-driven items]
        DRAWFACE -->|MODE_PICTURE| PICT[(raw image — no GUI face)]
        S_CAL & S_CALLUNAR & S_CLK & S_CLK12 & S_RND & S_CUSTOM -->|GFX_* primitives| GFXP[Adafruit_GFX drawing primitives<br/>text/7-seg/lines/rects/circles/bitmaps + u8g2 fonts]
        GFXP --> NP[GFX_nextPage(gfx, callback, user_data)<br/>invoke callback(black, color, x, y, w, h) for this page]
        NP -->|more pages?| FILL
        NP -->|done| ENDG[GFX_end — free buffer]
    end

    subgraph Callback [rendered page → EPD RAM]
        CB[callback(user_data, black_buf, color_buf, x, y, w, h)]
        CB -->|firmware:| DRVCB[epd driver write_image / write_prev / write_next<br/>(SSD16xx_WriteImage / UC81xx_WriteImage …)]
        CB -->|host emulator:| EMUCB[emulator.c DrawBitmap — Win32 StretchDIBits to window]
        CB -->|host tool:| RENDERCB[render_gui.c store — write to image buffer]
    end
    NP -.-> CB
    DRVCB --> SPI[SPI: EPD_WriteCmd/Data → panel RAM]
    SPI --> PANEL[(E-paper panel)]
    DRVCB --> REF[drv->refresh() / refresh_partial() — drive waveform]

    subgraph Fonts & lunar [data used by faces]
        FONT[u8g2_font.c / fonts.c / fonts_ui.c — embedded glyphs]
        LUNARC[Lunar.c — solar↔lunar, jieqi (24 solar terms), festivals, holidays]
        FONT -.-> GFXP

## 5. Display modes (`display_mode_t` — GUI.h)

```mermaid
flowchart LR
    subgraph Mode [gui_data_t.mode — set via EPD_CMD_SET_TIME / SET_GUI / config]
        P[MODE_PICTURE = 0 — raw image over BLE (WRITE_IMAGE)]
        CAL[MODE_CALENDAR = 1 — month grid, holidays, battery]
        CLK[MODE_CLOCK = 2 — 24 h clock face]
        RND[MODE_RANDOM = 3 — dice + 2 cards + 6 numbers (128×250 only)]
        CLK12[MODE_CLOCK_12H = 4 — 12 h clock + AM/PM]
        LUN[MODE_CALENDAR_LUNAR = 5 — calendar + lunar date]
        CUS[MODE_CUSTOM = 6 — JSON-driven clock face (MODE_CUSTOM)]
    end

    Refresh[ble_epd_on_timer decides when to redraw:]
    Refresh -.->|calendar / lunar @ every 86400 s (00:00)| CAL
    Refresh -.->|clock / clock12 @ every 60 s| CLK & CLK12
    Refresh -.->|random @ every 3600 s| RND
    Refresh -.->|force_update on any user command| Mode

    Partial[Partial (flicker-free) clock minute update — only when:<br/>mode CLOCK/CLOCK_12H, drv->refresh_partial != NULL,<br/>not top of hour, previous voltage known]
    Partial -.->|write_prev (old frame) + write_next (new frame) + refresh_partial| CLK

    style CAL fill:#e8f5e9,stroke:#2e7d32,stroke-width:2px
    style CLK fill:#e8f5e9,stroke:#2e7d32,stroke-width:2px
    style CLK12 fill:#e8f5e9,stroke:#2e7d32,stroke-width:2px
    style P fill:#ffebee,stroke:#c62828,stroke-width:2px
```

## 6. Panel / driver IC support matrix

| Driver IC | File | Model (id) | Size | Color | Partial refresh | Notes |
|-----------|------|------------|------|-------|-----------------|-------|
| SSD1680 | SSD16xx.c | `SSD1680_213_BW` / `_BWR` | 128×250 (2.13") | BW / BWR | ✅ (mode 2) | small-panel default target |
| SSD1619 | SSD16xx.c | `SSD1619_420_BWR` / `_BW` | 400×300 | BWR / BW | ❌ | |
| SSD1677 | SSD16xx.c | `SSD1677_750_HD_BWR` / `_BW` | 880×528 | BWR / BW | ❌ | |
| UC8176 | UC81xx.c | `UC8176_420_BW` / `_BWR` | 400×300 | BW / BWR | ❌ | |
| UC8159 | UC81xx.c | `UC8159_583_*` / `750_*` | 600×448 / 640×384 | BW / BWR | ❌ | |
| UC8179 | UC81xx.c | `UC8179_583_*` / `750_*` | 648×480 / 800×480 | BW / BWR | ❌ | |
| JD79668 | UC81xx.c | `JD79668_420_BWRY` | 400×300 | BWRY | ❌ | 4-color (2bpp) |
| JD79665 | UC81xx.c | `JD79665_750_*` / `583_*` | 800×480 / 648×480 | BWRY | ❌ | 4-color (2bpp) |

Color enum (`epd_color_t`): `COLOR_BW = 1`, `COLOR_BWR = 2`, `COLOR_BWRY = 3`.

## 7. Build configuration

| Item | Value |
|------|-------|

## 8. Data structures at a glance

```mermaid
classDiagram
    class ble_epd_t {
        +uint16_t service_handle
        +ble_gatts_char_handles_t char_handles
        +ble_gatts_char_handles_t app_ver_handles
        +uint16_t conn_handle
        +uint16_t max_data_len
        +bool is_notification_enabled
        +epd_model_t* epd
        +epd_config_t config
    }
    class epd_config_t {
        +uint8_t mosi_pin, sclk_pin, cs_pin, dc_pin, rst_pin
        +uint8_t busy_pin, bs_pin, model_id, wakeup_pin
        +uint8_t led_pin, en_pin, display_mode, week_start
        +uint8_t reserved, gui_lang, gui_lunar, gui_flip
    }
    class epd_model_t {
        <<const>>
        +epd_model_id_t id
        +epd_color_t color
        +const epd_driver_t* drv
        +epd_drv_ic_t ic
        +uint16_t width, height
    }
    class epd_driver_t {
        <<function pointer table>>
        +init(epd*)
        +clear(epd*, bool)
        +write_image(epd*, black, color, x, y, w, h)
        +write_ram(epd*, begin, black, data, len)
        +refresh(epd*)
        +[write_prev / write_next / refresh_partial]
        +sleep(epd*)
        +read_temp(epd*)
        +read_busy(epd*)
    }
    class gui_data_t {
        +display_mode_t mode
        +uint16_t color, width, height
        +uint32_t timestamp
        +uint8_t week_start
        +int8_t temperature
        +uint16_t voltage
        +char ssid[20]
        +gui_lang_t lang
        +bool lunar, flip
        +uint8_t dice[2], cards[2], numbers[6]
    }
    class Adafruit_GFX {
        +uint8_t* buffer      // black plane
        +uint8_t* color       // color plane (3c/4c)
        +int16_t page_height
        +int16_t current_page, total_pages
        +GFX_begin / GFX_firstPage / GFX_nextPage(callback)
        +GFX_draw* / GFX_printf drawing primitives
    }

    ble_epd_t --> epd_config_t : owns
    ble_epd_t --> epd_model_t : current panel
    epd_model_t --> epd_driver_t : drv vtable
    epd_gui_update_event_t --> ble_epd_t : p_epd
    epd_gui_update_event_t --> gui_data_t : built in epd_gui_update
    DrawGUI --> Adafruit_GFX : uses
    Adafruit_GFX --> buffer_callback : calls per page
    buffer_callback --> epd_driver_t : write_image / write_prev / write_next
```

## 9. Key file map (`firmware/`)

| Path | Role |
|------|------|
| `main.c` / `main.h` | Application entry, BLE stack, GAP/ADV/DFU, timers, WDT, power, main loop |
| `emulator.c` | Win32 host emulator of the panel (calls `DrawGUI`) |
| `EPD/EPD_service.c/.h` | BLE EPD service (GATT), command dispatcher (`EPD_CMD_*`), timer-triggered GUI updates, `epd_gui_update` |
| `EPD/EPD_driver.c/.h` | GPIO/SPI abstraction, low-level EPD commands, `epd_driver_t` vtable, `epd_model_t` model table, `epd_init()`, voltage ADC |
| `EPD/SSD16xx.c` | SSD16xx driver IC init/write/refresh/sleep (+ partial refresh variant) |
| `EPD/UC81xx.c` | UC81xx / JD796xx driver IC init/write/refresh/sleep |
| `GUI/GUI.c/.h` | `DrawGUI`, all clock/calendar/random/custom faces, lunar/holiday text |
| `GUI/Adafruit_GFX.c/.h` | Paged framebuffer, drawing primitives, UTF-8 decoder, `buffer_callback` type |
| `GUI/Lunar.c` / `fonts.c` / `fonts_ui.c` / `u8g2_font.c` | Solar↔lunar conversion, solar terms, festivals, embedded fonts |
| `Makefile.nRF52` | GCC build for nRF52811 + S112 |
| `Keil/*.uvprojx` | Keil MDK projects (nRF51/nRF52) |
| `tools/` | Host-side: `render_gui.c`, font/lunar table builders, `epd-cli`, OTA package scripts |
| `SDK/` | Nordic nRF5 SDK (12.3.0 legacy, 17.1.0 S112) |

---

**Legend:** arrows denote control/data flow; `──►` = direct call, `↬` = asynchronous event/timer, `┆` = host-side (not flashed).
| Main Makefile | `firmware/Makefile.nRF52` (GCC) |
| Target MCU | `nrf52811_xxaa` (Cortex-M4) |
| SDK | `firmware/SDK/17.1.0_ddde560` (also `12.3.0_d7731ad` present for legacy builds) |
| SoftDevice | S112 (`-DS112`, `nrf_sdh_*` API); legacy path uses `softdevice_handler.h` / `fstorage.h` |
| Toolchain | arm-none-eabi-gcc, `-Os -g3 -Wall -Werror`, `--specs=nano.specs`, `--gc-sections` |
| Variants | `VARIANT=vi` (default: `GUI_SMALL_ONLY`, `EPD_SMALL_ONLY`, `GUI_NO_ZH`), `VARIANT=zh` (`GUI_NO_VI`, `GUI_NO_EN`), `VARIANT=full` |
| Heap/Stack | `__HEAP_SIZE=2048`, `__STACK_SIZE=2048` (used by GUI paged framebuffer) |
| IDE projects | `firmware/Keil/*.uvprojx` — EPD/DFU for nRF51/nRF52 |
| Clock source | legacy: RC oscillator (`NRF_CLOCK_LF_SRC_RC`); S112: via `nrf_sdh_ble_default_cfg_set` |

Build flow: `make -f Makefile.nRF52` → `./_build/nrf52811_xxaa.hex`, then `nrfjprog` flash + `s112_nrf52_7.3.0_softdevice.hex`.
        LUNARC -.-> TM & LUNAR
    end

    style Caller fill:#e1f5fe,stroke:#01579b,stroke-width:2px
    style PANEL fill:#fff4dd,stroke:#bf9000,stroke-width:2px
    style EMU fill:#e1f5fe,stroke:#01579b,stroke-width:2px
```
    C3 --> DT
    C7 --> DT

    DT --> SPI
    SPI --> PANEL[(E-paper panel<br/>UC81xx / SSD16xx driver IC<br/>BW / BWR / BWRY)]

    style Central fill:#e1f5fe,stroke:#01579b,stroke-width:2px
    style PANEL fill:#fff4dd,stroke:#bf9000,stroke-width:2px
```
    GPIOTEH -.->|wake from sysoff| ADVSTART

    style LOOP fill:#fff4dd,stroke:#bf9000,stroke-width:2px
    style IDLE fill:#fff4dd,stroke:#bf9000,stroke-width:2px
```

    subgraph HOST [Host tools (Windows / PC) — not flashed]
        EMU[emulator.c — Win32 GUI emulates the panel<br/>DrawBitmap callback → DrawGUI]
        RENDER[tools/render_gui.c — render GUI to image file]
        FONT[tools/build_fonts.py, gen_lunar_table.py]
        OTA[tools/make-ota-*.bat, priv.pem — OTA packages]
    end

    classDef external fill:#f9f,stroke:#333,stroke-width:2px;
    classDef host fill:#e1f5fe,stroke:#01579b,stroke-width:2px;
    class Phone,EMU,RENDER,FONT,OTA host;
```