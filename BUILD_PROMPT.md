# KVB Departure Board — Build Prompt (v2, review-hardened)

> **For:** the implementation agent that will build this firmware (using the dynamic **Workflow** feature).
> **Companion:** [`RESEARCH.md`](./RESEARCH.md) — sourcing, fallbacks, raw verified findings. This prompt is self-contained.
> **Provenance:** the data API + stop ID were **verified live 2026-06-25**; the pin map matches the canonical CYD references. This v2 incorporates a 5-agent adversarial review — read §0.1 for what changed and why, because several "obvious" approaches are traps.

---

## 0. Your mission

Build a wall-mounted **live tram-departure display** for Cologne (KVB): the next departures of **line 9 at Weyertal**, both directions, real-time, styled to look like the official KVB boards — on an ESP32 "Cheap Yellow Display" (CYD).

**How to work:**
- Use the dynamic **Workflow** feature, but follow the **revised decomposition in §10** — it is deliberately *less* parallel than a naïve split, because this is a single firmware binary and integration drift is the main risk.
- **Define the full contracts in Phase A and make Phase A compile** (stubs are fine) before any parallel module work. Every cross-module boundary is a real header with final signatures.
- **You cannot flash the board or see the screen — a human does.** So your deliverable is *correct, complete, compiling* firmware **plus** a foolproof human bring-up path. Be honest about which acceptance criteria you can verify (§12).
- The one runtime behavior you *can* prove offline is **JSON parsing** — you must ship a host-side unit test for it (§10, §12).

### 0.1 What the review changed (do not regress these)
1. **Scope = "Balanced" (§1).** v1 = departure board + both themes + touch-to-wake + quiet hours, theme toggle via **raw long-press** (no calibration). **Deferred to phase 2:** on-screen Settings app, tap-zone navigation, anti-aliased smooth fonts, extra apps. This removes the calibration↔navigation deadlock.
2. **Fonts (§4.4):** generate a **real GFXFF font headlessly** (libre OFL TTF + `fontconvert`) covering German umlauts; convert API UTF-8 → Latin-1 before drawing. Documented fallback: built-in font + de-accent, **and report that you fell back.**
3. **Non-blocking fetch is mandatory (§6.2):** the HTTPS fetch runs in a **dedicated FreeRTOS task on core 0**; the UI reads a mutex-guarded snapshot. A blocking GET in `loop()` would freeze touch-to-wake and trip the watchdog.
4. **Cancelled trams must be detected (§3):** `realtimeTripStatus=="TRIP_CANCELLED"` / `delay=="-9999"` means **cancelled**, *not* "no realtime." They are flagged (`Departure::cancelled`) and rendered distinctly (destination struck-through + "Entfällt"), never as normal departures.
5. **Toolchain + secrets reality (§10, §9):** PlatformIO may not be installed; `secrets.h` is git-ignored. Bootstrap the toolchain first; ship a **placeholder `secrets.h`** so `pio run` actually compiles; if you cannot compile, **STOP and say so** — never declare "done" on unverified code.
6. **Backlight (§5, §7):** do **not** let TFT_eSPI own GPIO 21; `PowerManager` owns it via LEDC after `tft.init()`.
7. **Platform pin (§7):** pin `espressif32` (Arduino core 2.x) and use the **3-arg LEDC API**.

---

## 1. v1 scope (Balanced)

**IN v1:**
- One screen: the **DepartureScreen** (line 9 @ Weyertal, both directions, soonest first).
- **Both themes** (Modern default + Classic amber) — it's just a color/label swap.
- **Theme toggle via long-press** anywhere (≥ `LONGPRESS_MS`), persisted to NVS. Uses raw touch only → no calibration.
- **Touch-to-wake** (any touch) + **quiet-hours** dimming/off.
- Header **clock** (NTP, Europe/Berlin).
- The **multi-app framework** (`IScreen` + `ScreenManager`) — but only **one screen is registered** in v1. This keeps the growth path without the risk surface of a second interactive screen.
- A **host-side unit test** for the departure parser.

**DEFERRED to phase 2 (build the seams, don't build the features):**
- On-screen **Settings** app and **tap-zone navigation** (these need touch *calibration*, which is the deferred risky part).
- **Anti-aliased smooth (`.vlw`) fonts** (GUI tool needed) — v1 uses a headless-generated GFXFF font.
- Additional apps (weather, calendar, …).

Keep the `IScreen` interface and `ScreenManager` general enough that phase-2 screens slot in, but do **not** implement navigation UI in v1.

---

## 2. Hardware — target board

**ESP32-2432S028R CYD** — ESP32-WROOM-32, **520 KB SRAM, NO PSRAM**, 2.8″ 240×320 TFT, resistive **XPT2046** touch, **CH340** USB-serial.

**Display driver — CONFIRMED ST7789.** This unit has **two USB ports (micro-USB + USB-C)** → the dual-USB **CYD2USB** variant, which uses **ST7789**. **Build/flash `[env:cyd_st7789]`** (BGR + inversion handling baked in). Keep `[env:cyd_ili9341]` only as a fallback if the display is blank or colors look wrong. Flash via the **USB-C** port; serial enumerates as `/dev/cu.usbserial-110` (CH340, built-in macOS driver — no WCH install needed). Do **not** auto-detect via SPI ID read.

### Pin map (same across variants; only the driver block differs)
**TFT — HSPI:** MOSI 13 · MISO 12 · SCLK 14 · CS 15 · DC 2 · RST −1 · **BL 21** (active HIGH, LEDC PWM, owned by `PowerManager`).
**Touch XPT2046 — separate VSPI:** T_CLK 25 · T_CS 33 · T_DIN/MOSI 32 · T_DO/MISO 39 (in-only) · T_IRQ 36 (in-only).
**Other (future):** RGB LED R4/G16/B17 (**active LOW** — drive HIGH at boot so it's off); LDR 34; speaker 26; SD CS5/MOSI23/MISO19/SCK18. **Input-only: 34/35/36/39 (never outputs).**

Touch SPI begin order is load-bearing: `touchSPI.begin(25 /*SCLK*/, 39 /*MISO,in-only*/, 32 /*MOSI*/, 33 /*CS*/);`.

**Orientation:** landscape via `tft.setRotation(ROTATION)` (`ROTATION=1` default; `3` if upside-down — a `config.h` constant; see §13). No touch coordinate mapping is needed in v1 (no tap zones).

**macOS/CH340:** recent macOS usually has a built-in CH34x driver; else install WCH `ch34xser_macos` v1.7+ and approve in Privacy & Security. Port: `/dev/cu.wchusbserial*`.

---

## 3. Data source — KVB real-time departures (VERIFIED LIVE)

**Endpoint (no key, HTTPS GET):**
```
https://efa.vrr.de/vrr/XML_DM_REQUEST?outputFormat=JSON&language=de&type_dm=stop&name_dm=de:05315:13122&mode=direct&useRealtime=1&limit=8
```
- **Weyertal = `de:05315:13122`.** Only **line 9** serves it; directions: `Köln Sülz Hermeskeiler Platz` (west) and `Köln Rath/Heumar Königsforst` (east).
- Classic JSON gives `countdown` (minutes, **already delay-adjusted** — confirmed) and `delay` (minutes); times are **local Berlin** → no on-device date math for departures.

### Response shape (one `departureList[]` element)
```json
{ "countdown": "8", "realtimeTripStatus": "",
  "servingLine": { "number": "9", "direction": "Köln Sülz Hermeskeiler Platz", "delay": "3" } }
```

### Parsing — implement as a PURE function (host-testable)
Signature (no Arduino/network deps): `int parseDepartures(const char* json, Departure* out, int maxOut);`
Rules:
1. Guard: if `deserializeJson(...)` returns an error → return −1 (caller treats as soft failure).
2. `JsonArrayConst list = doc["departureList"];` if `list.isNull()` → return 0 (valid "no departures").
3. For each element, keep only `servingLine.number == "9"`.
4. **Cancellation:** set `cancelled=true` and **keep** the entry if `realtimeTripStatus == "TRIP_CANCELLED"` (or `STOP_CANCELLED`) **or** `servingLine.delay == "-9999"`. (`-9999` = cancelled on efa.vrr.de — NOT "no realtime".) The screen renders cancelled rows struck-through with "Entfällt".
5. `countdownMin = atoi(countdown)` (parse the string). If `countdown` absent/empty → skip the row (unknown).
6. **Realtime flag:** `delay` **absent** OR the trip cancelled → `realtime=false`, `delayMin=0` (scheduled-only; the `-9999` sentinel is never parsed as a delay). Otherwise `realtime=true`, `delayMin=atoi(delay)` (may be 0 or, rarely, negative for an early tram).
7. Copy `direction` into `dest` with the **UTF-8-safe bounded copy** helper (§6.4).
8. Sort `out[0..n)` by `countdownMin` ascending.
Return count. The caller renders the soonest `ROW_COUNT` (§4).

### ArduinoJson v7 filter (include `realtimeTripStatus`)
```cpp
JsonDocument filter;
JsonObject d = filter["departureList"].add<JsonObject>();
d["countdown"] = true;
d["realtimeTripStatus"] = true;            // needed to detect cancellation
d["servingLine"]["number"]    = true;
d["servingLine"]["direction"] = true;
d["servingLine"]["delay"]     = true;
// deserializeJson(doc, stream, DeserializationOption::Filter(filter)); + http.useHTTP10(true)
```

### Fetch/network rules (run on the fetch task, §6.2)
- Stream from `http.getStream()` (never `getString()`). `http.useHTTP10(true)`. Set `http.setConnectTimeout(4000)` and `http.setTimeout(4000)`.
- TLS: `client.setInsecure()` for v1. Set a real header `User-Agent: KVB-CYD/1.0 (ESP32)`.
- **Treat ALL of these as a soft failure** (keep last-good data + advance the stale state, do **not** blank): non-200, redirects, 429/503 (honor `Retry-After` if present), `Content-Type` not JSON, `DeserializationError`, or a 200 body with no `departureList`.
- **Backoff:** on failure, retry 5s→10s→20s→40s capped at `MAX_BACKOFF_MS`; reset to `POLL_INTERVAL_MS` on success. Never give up. Add `±JITTER_MS` to the normal poll.
- **Reuse** the `WiFiClientSecure`/`HTTPClient` objects across polls (don't reallocate each time — heap fragmentation on a 24/7 device).
- **WiFi link** has its own small state machine (CONNECTED / RECONNECTING / DOWN) with backoff; while DOWN, show the offline state and don't busy-loop `connect()`.

---

## 4. UI spec

**Landscape 320×240.** Header bar + departure rows. **All on-screen text is German** (serial/debug may be English).

### 4.1 Normal layout
```
+--------------------------------------------------------+ y=0
| [header h=36]  Weyertal                        13:08   |  stop left · clock right
+--------------------------------------------------------+ y=36
| [ 9 ]  Königsforst                            4 Min    |  row h=51 (×4 → 240)
| [ 9 ]  Sülz                                   7 Min    |
| [ 9 ]  Heumarkt                               sofort   |
| [ 9 ]  Sülz                                  14 Min    |
+--------------------------------------------------------+ y=240
```
- `ROW_COUNT=4` shown; **fetch `FETCH_LIMIT=8`** (covers both directions; keep these two independent).
- **Destination label = SHORT KVB-sign names** (render-time; store full `dest`): KVB strips the `"Köln "` city prefix and shows the short district/terminus. Mapping (order matters — Königsforst first, since the east string `"Köln Rath/Heumar Königsforst"` also contains `"Heumar"`): contains `"nigsforst"`/`"Rath"` → `Königsforst`; contains `"Hermeskeiler"` → `Sülz`; contains `"Heumarkt"` → `Heumarkt` (east short-turn terminus); else strip a leading `"Köln "`. (Supersedes the earlier "Hermeskeiler Platz / no prefix stripping" rule — the live API shows Sülz/Heumarkt/Königsforst depending on service.)
- **Minutes:** show `countdownMin` only. `<n> Min` (capital M, one space, `Min` in secondary color), right-aligned. If `countdownMin <= 0` → `sofort` (lowercase, accent color, no `Min`). **No `+delay` in v1.**
- **Scheduled-only marker:** if `realtime == false`, draw that row's minutes in the **secondary/grey** color (the "no live data" cue). No other marker.
- **Ellipsize** the destination by measuring `tft.textWidth()` against the actual loaded font and trimming until it fits the column — do **not** hard-code a pixel width.
- **No date, no platform number, no client-side minute ticking** (trust the server `countdown`; refresh only on a successful fetch), **no blinking** in v1.

### 4.2 Required states (define all — these are what the human sees first)
| State | Trigger | Render |
|---|---|---|
| Boot/splash | startup | themed background + `KVB` + `Weyertal` |
| Connecting | WiFi not up | header (stop name, no clock) + centered `Verbinde…` |
| No WiFi | WiFi failed/down | centered `Kein WLAN` |
| No data yet | WiFi up, no successful fetch | centered `Keine Verbindung` (or `Verbinde…` until first attempt finishes) |
| Empty list | fetch OK, 0 line-9 deps | header + centered `Keine Abfahrten` |
| Stale | `now − lastOkMs > STALE_AFTER_MS` | normal rows + a small dot left of the clock in secondary color; optionally dim minutes |
| NTP unsynced | clock not synced | header shows **stop name**, clock hidden (don't show a wrong time) |

Never leave the row area blank/garbage; always render header + a centered message.

### 4.3 Themes (define as a `Theme` struct: colors + the loaded font handle; derive 565 via `tft.color565(0xRR,0xGG,0xBB)`)
| Token | 🔵 Modern (default) | 🟠 Amber |
|---|---|---|
| Background | `#0A1A2F` | `#000000` |
| Header bar | `#E2001A` (white text) | `#000000` (amber text) |
| Primary text | `#FFFFFF` | `#FF9500` |
| Secondary (`Min`, scheduled-only, stale dot) | `#B8C2CC` | `#B36A00` |
| Line-9 marker | salmon badge `#F39087`, white `9` | **no badge** — `9` as bold amber text |
| `sofort` / imminent | `#E2001A` | bright amber (solid, no blink) |

### 4.4 Fonts (DECISION: agent generates a real font headlessly)
- **Primary path:** generate a **GFXFF** font header from a **libre OFL TTF** (e.g. Inter, Public Sans, or Noto Sans) using the **headless** Adafruit `fontconvert` CLI (build it with freetype, or use an equivalent headless TTF→GFXFF script — **not** the GUI smooth-font tool). Generate the glyph range **0x20–0xFF** so it includes the German umlauts at their **Latin-1** codepoints (Ä 0xC4, Ö 0xD6, Ü 0xDC, ä 0xE4, ö 0xF6, ü 0xFC, ß 0xDF). Commit the header(s) under `src/fonts/`, at the sizes you need (header ~18, destination ~22, minutes ~24, badge ~28).
- **UTF-8 → Latin-1:** the API returns UTF-8; GFXFF fonts index by single byte. Add a shared `utf8ToLatin1(const char* src, char* dst, size_t n)` that maps the 7 German two-byte sequences to their single Latin-1 byte and passes ASCII through. Apply it to any string before `drawString`.
- **Fallback (only if you cannot build/run the converter or fetch a libre TTF):** use a built-in TFT_eSPI **GFXFF FreeFont** and a `deumlaut()` helper (ä→ae, ö→oe, ü→ue, ß→ss). **If you take this path, state it loudly in the README and your final report** — it's a known fidelity compromise the human accepted only as a fallback.
- **Acceptance:** the strings `Sülz`, `Königsforst`, `sofort` must render with **no missing/▢ glyphs** (checked by the human; also assert your generated font's `last >= 0xFC`).

---

## 5. Behavior — power / touch / quiet hours (no calibration needed)

- **Backlight:** `PowerManager` owns GPIO 21 via **LEDC**, attached **after** `tft.init()`. Use the **3-arg (core 2.x) API**: `ledcSetup(ch,5000,8); ledcAttachPin(21,ch); ledcWrite(ch,level);` (level 0–255, active HIGH). Do **not** define `TFT_BL`/`TFT_BACKLIGHT_ON` in build flags.
- **Quiet hours** (`QUIET_START`..`QUIET_END`): inside → `QUIET_MODE` OFF (level 0) or DIM (`QUIET_DIM_LEVEL`); outside → `BRIGHT_LEVEL`. Depends on NTP; if unsynced, stay bright, and re-evaluate immediately on first sync.
- **Touch-to-wake:** any touch during quiet hours → full brightness for `WAKE_TIMEOUT_MS`, then revert. Detect via raw XPT2046 (`ts.touched()` / T_IRQ). **The first touch after a wake is consumed by the wake** and not dispatched as a gesture.
- **Theme toggle:** a **long-press** (held ≥ `LONGPRESS_MS`) anywhere cycles Modern↔Amber and persists to NVS. Raw touch only — no coordinate mapping. (Outside quiet hours, where the screen is already on, a long-press toggles directly.)
- **No deep sleep.** WiFi stays up; the fetch task keeps polling.
- **Watchdog:** the Arduino `loopTask` must keep running (it will, since the fetch is off-thread). Ensure the fetch task yields/feeds the WDT during long operations.

---

## 6. Architecture

### 6.1 Contracts (Phase A — full signatures, must compile with stubs)
Declare these as headers so every Phase-B module compiles independently:
- `IScreen` — `onEnter()/onExit()/update(uint32_t nowMs)->bool isDirty/render(bool full)/onTouch(...)/name()`. **Contract:** `update()` is non-blocking and returns/sets a dirty flag; ScreenManager calls `render(true)` once after `onEnter`, then each loop calls `update()` and only calls `render(false)` when dirty; **only the UI/loop thread touches the TFT**; the single shared row-Sprite is owned by `Display` and pre-allocated once.
- `IDepartureProvider` — `int getDepartures(Departure* out, int max)`, `uint32_t lastUpdateMs()`, `bool isStale()`, `bool isOnline()`. (Read-only snapshot for the UI.)
- `Clock` — `bool localTime(struct tm&)`, `bool synced()`, `bool isQuietHours()`.
- `ITouch` — raw: `bool pressed()`, plus the wake/long-press detection feeding `PowerManager`.
- `Settings` — the **sole** NVS owner: fixed namespace, documented keys, typed getters with defaults, a `schemaVersion`; on any NVS error, return defaults.
- Shared structs/utils: `Departure`, `Theme`, `utf8ToLatin1()`, `deumlaut()`, and `elapsed(uint32_t last, uint32_t now)` (rollover-safe: `(uint32_t)(now-last)`).

### 6.2 The fetch task (mandatory non-blocking design)
- `DepartureService` starts a **FreeRTOS task pinned to core 0** (`xTaskCreatePinnedToCore(..., 8192, ..., 0)`; 8 KB stack — mbedTLS is hungry).
- Task loop: wait poll interval → fetch + `parseDepartures()` into a scratch buffer → take mutex → publish into the shared snapshot + update `lastUpdateMs`/online/stale → give mutex → delay (with backoff/jitter).
- `getDepartures()/isStale()/...` read the snapshot under the mutex. The UI **never** blocks on the network.

### 6.3 Data model
```cpp
struct Departure {
  uint8_t line;          // 9
  char    dest[48];      // full direction string (UTF-8 in, Latin-1 for draw)
  int16_t countdownMin;  // delay-adjusted; <=0 => "sofort"
  int16_t delayMin;      // valid only if realtime
  bool    realtime;      // delay field present and != -9999
  bool    cancelled;     // TRIP/STOP_CANCELLED or delay=="-9999" (kept + flagged)
};
```
(`dest[48]`: the two known strings are 30 bytes; 48 gives margin for diversion/SEV variants. Truncate UTF-8-safely.)

### 6.4 Shared helpers (Phase A)
- `utf8ToLatin1()` (render path), `deumlaut()` (fallback), `elapsed()` (every timer uses it — `millis()` rolls over at ~49.7 days on a 24/7 device), and a **UTF-8-safe bounded copy** (never cut mid-codepoint).

### 6.5 Heap discipline (24/7 uptime)
Reuse the TLS client + a single pre-allocated row Sprite; no `String` in the render/parse hot paths; log `ESP.getFreeHeap()` and `ESP.getMaxAllocHeap()` each fetch. Phase D includes a **soak check** (largest free block must not trend down over a multi-hour mock run).

---

## 7. Tech stack
- **PlatformIO**, `framework = arduino`, **`platform = espressif32@6.9.0`** (pinned; Arduino core 2.x). **No `BOARD_HAS_PSRAM`.** (If you prefer core 3.x, the pinned `pioarduino` platform + 1-arg `ledcAttach` is the alternative — but default to official 2.x for reproducibility.)
- **TFT_eSPI** `@^2.5.43` (display via build flags). **XPT2046_Touchscreen pinned to a specific git commit** (not a moving `master`). **ArduinoJson `@^7.4.3`**. `Preferences` (NVS), `time.h`/`configTzTime`.
- Clock TZ: `configTzTime("CET-1CEST,M3.5.0/2,M10.5.0/3", "pool.ntp.org", "time.cloudflare.com");`

---

## 8. `config.h` — committed defaults (real values, not "e.g.")
```cpp
#define STOP_ID            "de:05315:13122"
#define EFA_HOST           "efa.vrr.de"
#define USER_AGENT         "KVB-CYD/1.0 (ESP32)"
#define FETCH_LIMIT        8
#define ROW_COUNT          4
#define POLL_INTERVAL_MS   45000
#define JITTER_MS          5000
#define MAX_BACKOFF_MS     45000
#define STALE_AFTER_MS     (2 * POLL_INTERVAL_MS)   // ~90 s
#define DEFAULT_THEME      THEME_MODERN
#define LONGPRESS_MS       1500
#define WAKE_TIMEOUT_MS    30000
#define QUIET_START_H      23
#define QUIET_END_H        6
#define QUIET_MODE         QUIET_DIM        // or QUIET_OFF
#define QUIET_DIM_LEVEL    20               // of 255
#define BRIGHT_LEVEL       255
#define ROTATION           1                // 3 if mounted upside-down
#define TZ_STRING          "CET-1CEST,M3.5.0/2,M10.5.0/3"
```

---

## 9. `platformio.ini` (two display envs + native test; no backlight flags)
```ini
[env]
platform = espressif32@6.9.0
framework = arduino
monitor_speed = 115200
upload_speed = 921600
lib_deps =
    bodmer/TFT_eSPI@^2.5.43
    bblanchon/ArduinoJson@^7.4.3
    https://github.com/PaulStoffregen/XPT2046_Touchscreen.git#<PIN_A_COMMIT_SHA>

[tft_common]
build_flags =
    -D USER_SETUP_LOADED
    -D TFT_WIDTH=240
    -D TFT_HEIGHT=320
    -D TFT_MISO=12
    -D TFT_MOSI=13
    -D TFT_SCLK=14
    -D TFT_CS=15
    -D TFT_DC=2
    -D TFT_RST=-1
    -D USE_HSPI_PORT
    -D LOAD_GLCD
    -D LOAD_GFXFF
    -D SPI_FREQUENCY=55000000
    -D SPI_READ_FREQUENCY=20000000
; NOTE: no TFT_BL / TFT_BACKLIGHT_ON — PowerManager owns GPIO 21 via LEDC.
; NOTE: touch is on VSPI via XPT2046_Touchscreen, not TFT_eSPI's TOUCH_CS.

[env:cyd_ili9341]            ; single-USB / ILI9341 — FALLBACK ONLY (this unit is ST7789)
extends = env
build_flags = ${tft_common.build_flags} -D ILI9341_2_DRIVER

[env:cyd_st7789]             ; dual-USB / ST7789 — *** THIS UNIT: flash this one ***
extends = env
build_flags = ${tft_common.build_flags} -D ST7789_DRIVER -D TFT_RGB_ORDER=TFT_BGR -D TFT_INVERSION_OFF

[env:native]                 ; host-side unit test for parseDepartures()
platform = native
build_flags = -std=c++17
lib_deps = bblanchon/ArduinoJson@^7.4.3
```
> The human switches variants by choosing the **upload env**, not by editing flags. `secrets.h` (git-ignored) holds WiFi creds; ship a placeholder so this compiles (§10).

---

## 10. Build plan & Workflow decomposition (revised)

**Phase A.0 — Environment bootstrap (do first, single agent):** ensure `pio` exists (`pip install -U platformio` if needed); run `pio pkg install` for `[env:cyd_ili9341]` to pre-fetch the platform/toolchain/libs; confirm an empty sketch compiles. **If the toolchain cannot be installed or downloaded here, STOP and report that the "compiles cleanly" criterion cannot be self-verified** — do not proceed to "done."

**Phase A — Contracts + scaffold (single agent; must `pio run` green with stubs):** project tree, both `platformio.ini` envs + `[env:native]`, `config.h` (the committed defaults), placeholder `secrets.h` + `secrets.example.h` + `.gitignore` (ignore `.pio/`, `include/secrets.h`), the `IScreen`/`IDepartureProvider`/`Clock`/`ITouch`/`Settings` headers, `Departure`/`Theme`, the shared helpers (§6.4), the two theme definitions, **and the generated font header(s)** (§4.4) or the documented de-accent fallback. Add a compile-time `#error` in `secrets.h` template guiding the human if it's missing.

**Phase B — Modules (≤3 groups in parallel; each must compile against Phase-A headers):**
- **Group 1 — Data:** `DepartureService` (the core-0 fetch task + reuse-client + backoff + WiFi state machine) and the pure `parseDepartures()`; **plus the `[env:native]` unit test** feeding the §3 sample JSON *and cancelled-trip fixtures* (assert they are kept and flagged `cancelled`), and `Clock` (NTP + `isQuietHours`).
- **Group 2 — UI:** `Display` (TFT + shared row-Sprite + theme), `DepartureScreen` (rows + all §4.2 states + stale dot), `ScreenManager` (registers one screen).
- **Group 3 — Power/Touch:** `PowerManager` (LEDC, quiet hours, wake) + `Touch` (raw read, long-press → theme toggle, first-touch-after-wake swallow) + `Settings` (NVS).

**Phase C — Integration (single agent):** `main.cpp` wiring; compile **incrementally as each group lands**, not once at the end.

**Phase D — Verify (single agent):** `pio run` for `cyd_ili9341`, `cyd_st7789`, and `native` → zero errors/warnings; run the native unit test; static self-review vs §11; produce `README.md` with the **numbered human bring-up checklist**; report explicitly which §12 items are human-pending and whether the font fell back to de-accent.

**Phase 0 bring-up sketch** (separate `[env:bringup]`, can be built in Group-2 time): fills the screen with color bars + text + a salmon rounded rect (driver/colors check), prints raw touch coords on touch (touch-alive check), connects WiFi + does one EFA GET and prints parsed departures (data check), and sweeps the backlight (LEDC check). This unit is the ST7789 dual-USB variant → build/flash `cyd_st7789`; serial tells the human "blank/wrong colors? try `cyd_ili9341` instead." Do **not** auto-detect the driver.

---

## 11. First-build gotchas (carry into the code)
1. Blank screen = wrong driver → flash the other env. 2. Configure TFT_eSPI via build flags, never `User_Setup.h`. 3. ST7789 colors: `TFT_BGR` + toggle inversion if photo-negative. 4. **Backlight owned by LEDC/PowerManager, not TFT_eSPI** (no `TFT_BL` flag); attach after `tft.init()`; 3-arg LEDC API on core 2.x. 5. No PSRAM → no full-screen buffer; one pre-allocated row Sprite; filter the JSON. 6. Fetch is **off-thread** (core 0); UI never blocks; reuse the TLS client. 7. Cancelled trams (`-9999`/`TRIP_CANCELLED`) are flagged + shown struck-through ("Entfällt"), not dropped. 8. Soft-fail on every network/parse error; keep last-good + stale dot; never blank. 9. UTF-8→Latin-1 before drawing; font must cover umlauts (or de-accent fallback). 10. `elapsed()` everywhere (millis rollover). 11. Input-only pins 34/35/36/39; RGB LED active-LOW → drive HIGH at boot in `setup()`. 12. Colors via `color565()` from the §4 hex.

---

## 12. Acceptance criteria (split honestly)

**A. Agent-verifiable (must pass before handoff):**
- `pio run` succeeds for `cyd_ili9341`, `cyd_st7789`, **and** `native` — zero errors/warnings.
- The **native unit test passes**: parses the sample JSON to the expected `Departure[]`, sorted by countdown, with the cancelled-trip fixtures **kept and flagged** `cancelled`.
- Static self-review vs §11 passes; structural checks: no `BOARD_HAS_PSRAM`; no `TFT_BL`/`TFT_BACKLIGHT_ON`; `secrets.h` git-ignored + placeholder present; generated font covers umlauts (or de-accent active + reported); `color565()` used; input-only pins never outputs; fetch runs on a separate task.

**B. Human-verifies on device (README checklist):**
- Flash `cyd_st7789` (this unit's variant); if blank/wrong colors → fall back to `cyd_ili9341`; colors correct.
- Departures show line 9 both directions, soonest first, correct countdowns + `sofort`; `Sülz`/`Königsforst` render with no missing glyphs; clock correct.
- Long-press toggles theme and it persists across reboot.
- Quiet hours dim/off; any touch wakes within ~200 ms; first touch after wake doesn't also toggle theme.
- Pull the network → stale dot appears, last data stays, no blank, no reboot; recovers when restored.

---

## 13. Open items to confirm on device (human)
- ~~USB-port count → which env~~ **RESOLVED: dual-USB (micro + USB-C) → `cyd_st7789`.**
- **Screen rotation** 1 vs 3 (`ROTATION` in `config.h`).
- **WiFi SSID/password** in `secrets.h`; **quiet-hours window** + DIM/OFF in `config.h`.
- (Phase 2) touch **calibration** — only needed when tap-zone navigation/Settings is added.

---

## 14. References
See [`RESEARCH.md`](./RESEARCH.md) for full sourcing, the rapidJSON/HAFAS fallbacks, the complete pin map with onboard peripherals, and all caveats. Anchors: witnessmenow CYD repo + RNT + Mischianti (hardware); EFA `XML_DM_REQUEST` on `efa.vrr.de/vrr/` + derf `Travel::Status::DE::VRR` (data); KVB line-9 SVG `#F39087` + KVB "KVB-Minute" blog (design).
