# KVB Departure Board — Research Dossier

Consolidated findings from five parallel research agents (2026-06-25). This is the evidence behind [`BUILD_PROMPT.md`](./BUILD_PROMPT.md): raw verified facts, alternatives/fallbacks, caveats, and sources. Where something was **verified live**, it's marked ✅.

---

## 1. Hardware — ESP32-2432S028R "Cheap Yellow Display" (CYD)

**Identity:** the "RUIZHI" Amazon board is a rebadged **Sunton ESP32-2432S028R** CYD. ESP32-WROOM-32, **520 KB SRAM, no PSRAM**, 2.8″ 240×320 TFT, resistive **XPT2046** touch, **CH340** USB-serial. Family ID confirmed; **display controller CONFIRMED ST7789** — this unit has two USB ports (micro-USB + USB-C), i.e. the dual-USB CYD2USB variant → flash `cyd_st7789` with `TFT_BGR` (toggle inversion if photo-negative). Connected/flashed via USB-C, port `/dev/cu.usbserial-110`.

**Driver ambiguity & how to resolve:**
- **1 USB port (micro-USB) → ILI9341** (single-USB "R" variant). **2 USB ports (micro + USB-C) → ST7789** (dual-USB variant; needs `TFT_BGR`, inversion off). This single/dual-USB tell is the community's primary heuristic.
- Definitive: try-both. Flash ILI9341 config + a color test; if blank/garbled/inverted → reflash ST7789 config. One is correct.
- ID readback over SPI is unreliable on these boards (MISO weakly driven), so don't trust a failed ID read.

**Full pin map (GPIO):**

| Block | Signal → GPIO |
|---|---|
| TFT (HSPI) | MOSI 13 · MISO 12 · SCLK 14 · CS 15 · DC 2 · RST −1 (tied to EN) · BL 21 (active HIGH, PWM) |
| Touch XPT2046 (VSPI, separate bus) | T_CLK 25 · T_CS 33 · T_DIN/MOSI 32 · T_DO/MISO 39 · T_IRQ 36 |
| microSD (SPI) | CS 5 · MOSI 23 · MISO 19 · SCK 18 |
| RGB LED (**active LOW**) | R 4 · G 16 · B 17 |
| Sensors/audio | LDR 34 (ADC, in-only) · Speaker 26 |
| Headers / free | GPIO 22, 27, 35 (35 in-only); P1 serial = TX1/RX3 |
| Input-only pins | 34, 35, 36, 39 (never outputs) |

**Backlight dimming (Arduino core 2.x — the pinned platform):** `ledcSetup(ch,5000,8); ledcAttachPin(21,ch); ledcWrite(ch,0..255);` — attach AFTER `tft.init()`, and do **NOT** define `TFT_BL`/`TFT_BACKLIGHT_ON` (TFT_eSPI's `init()` would `pinMode/digitalWrite` GPIO 21 and fight the PWM → dimming silently breaks). (Core 3.x via the pioarduino platform uses the 1-arg `ledcAttach(21,5000,8)` form.)

**Touch wiring pattern (load-bearing):**
```cpp
#include <XPT2046_Touchscreen.h>
#include <SPI.h>
#define XPT2046_CLK 25
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CS  33
#define XPT2046_IRQ 36
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);
// touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS); ts.begin(touchSPI); ts.setRotation(1);
```
Raw values ≈ 200–3800 (not pixels). Typical start constants: `X_MIN≈200 X_MAX≈3700 Y_MIN≈240 Y_MAX≈3800` — **measure per unit**. Calibrate at rotation 0, then apply rotation.

**TFT_eSPI driver blocks** (set via `build_flags`, see BUILD_PROMPT §8):
- ILI9341 variant: `ILI9341_2_DRIVER` (the `_2` driver carries the correct init/inversion for these panels — no explicit inversion line).
- ST7789 variant: `ST7789_DRIVER` + `TFT_RGB_ORDER TFT_BGR` + `TFT_INVERSION_OFF` (toggle inversion if photo-negative).
- For LVGL (not used here, but if ever): `LV_COLOR_16_SWAP 1`, else scrambled colors.

**macOS / CH340:** recent macOS usually has a built-in CH34x driver; otherwise install WCH `ch34xser_macos` v1.7+ (Apple-Silicon native) and approve in Privacy & Security, reboot. Don't double-install (built-in + WCH) — creates dead duplicate ports. Port: `/dev/cu.wchusbserial*` or `/dev/cu.usbserial*`.

**Known-good baseline lib (reference only — NOT a project dependency):** `rzeldent/esp32-smartdisplay` auto-configures display+touch+LVGL for `ESP32-2432S028R/C`. Handy to cross-check pins/behavior; the build uses TFT_eSPI, **not LVGL** — do not add this lib.

**Sources:** witnessmenow/ESP32-Cheap-Yellow-Display (repo + `DisplayConfig/` & `/CYD2USB/`); issue #278 (R vs non-R, ILI9341 vs ST7789); Random Nerd Tutorials (CYD overview, pinout, LVGL, touch calibration); Mischianti CYD high-res pinout; Bodmer/TFT_eSPI discussion #3018 (colors/BGR/inversion); WCHSoftGroup/ch34xser_macos.

---

## 2. Real-time data API

**Recommended ✅ — EFA departure monitor, classic JSON, no key:**
```
https://efa.vrr.de/vrr/XML_DM_REQUEST?outputFormat=JSON&language=de&type_dm=stop&name_dm=de:05315:13122&mode=direct&useRealtime=1&limit=8
```
- Cologne (VRS tariff area) departures are served key-free by the **VRR** EFA host (`efa.vrr.de/vrr/`, the DELFI/national backend). The VRS-branded hosts are not openly usable (see caveats).
- **Weyertal = `de:05315:13122`** (EFA `stopId` 22000154; "Sülz, Weyertal" / "Köln Sülz Weyertal"). Only **line 9** serves it. Termini: **Köln Sülz Hermeskeiler Platz** (west) and **Köln Rath/Heumar Königsforst** (east). ✅
- **Why classic JSON over rapidJSON:** classic returns precomputed **`countdown`** (minutes, delay-adjusted) and **`delay`** (minutes), plus `dateTime`/`realDateTime` as `{hour,minute}` → **no UTC/date math on the MCU**. rapidJSON returns ISO-8601 **UTC** timestamps (`departureTimePlanned`/`departureTimeEstimated`) requiring on-device math.
- **Measured payloads are rapidJSON figures**: `limit=2` ≈ 2.9 KB, `limit=3` ≈ 3.9 KB, `limit=5` ≈ 6.1 KB. **Classic JSON (what the build uses) is LARGER** (verbose per-element `dateTime`/`realDateTime` objects) — estimate ~8–12 KB at `limit=8`, not yet measured. Either way: **stream + Filter** (never `getString()`); the parsed doc stays tiny, only the wire bytes differ. `Content-Type: application/json`.
- **Real-time confirmed ✅:** a live sample showed planned 11:05 vs estimated 11:08 = **+3 min**, `realtimeStatus:["MONITORED"]`, `isRealtimeControlled:true`.
- **`delay` encoding (CORRECTED — live-verified):** on `efa.vrr.de`, `delay` is **omitted** when a trip has no realtime yet (→ scheduled-only), and is **`"-9999"` when the trip is CANCELLED** (usually with `realtimeTripStatus="TRIP_CANCELLED"`). `-9999` is **NOT** a "no realtime" marker. Rule: absent → scheduled-only; `-9999` → **drop as cancelled**; else integer minutes (0, or rarely negative for an early tram). Do **not** treat "negative" as "no realtime" — that masks cancellations. (A live `limit=15` sample contained a `TRIP_CANCELLED` / `delay="-9999"` / `countdown="52"` element that the old rule would have shown as a normal "52 Min" departure.)
- **TLS:** wildcard `*.vrr.de`, DigiCert/Thawte root, valid through Nov 2026. `setInsecure()` works, or pin the root / use a CA bundle. Certs rotate yearly → don't pin a leaf cert.
- **Polling:** no documented public rate limit; be a good citizen — 1 req / 30–60 s, real `User-Agent`, jitter, backoff. Keep `limit` 6–8.

**Param reference (`XML_DM_REQUEST`):** `outputFormat=JSON|rapidJSON` · `name_dm=<global id>` · `type_dm=stop` · `mode=direct` · `useRealtime=1` · `limit=N` · `language=de` · optional `itdDate=YYYYMMDD&itdTime=HHMM` (omit → "now", which means the **server clock** drives countdowns — no RTC/NTP needed for departures).

**Stop-ID lookup (do once on a PC):**
```
https://efa.vrr.de/vrr/XML_STOPFINDER_REQUEST?outputFormat=rapidJSON&type_sf=any&name_sf=Weyertal%20K%C3%B6ln
```
→ `locations[].id = "de:05315:13122"`. ID scheme: global/DHID `de:05315:13122` = `country:AGS(Köln=05315):stop-no` (portable, prefer this); EFA numeric `22000154` is internal.

**Classic JSON departure element (real):**
```json
{ "stopName":"Köln Sülz Weyertal", "platform":"12", "countdown":"8",
  "dateTime":{"hour":"13","minute":"5"}, "realDateTime":{"hour":"13","minute":"8"},
  "servingLine":{"number":"9","direction":"Köln Sülz Hermeskeiler Platz","delay":"3"} }
```

### Fallback options (documented, not recommended for v1)
- **rapidJSON** (`outputFormat=rapidJSON`): cleaner schema, but UTC timestamps + on-device math. Element under `stopEvents[]` with `departureTimePlanned/Estimated`, `transportation.{number,destination.name,product.class}` (class 4 = Stadtbahn).
- **KVB native HAFAS `/gate`** ✅ reachable: `POST https://auskunft.kvb.koeln/gate`, auth `{type:"AID", aid:"Rt6foY5zcTTRXMQs"}`, client `{type:"WEB",id:"HAFAS",name:"webapp"}`. **No salt/checksum** (so POST-able from ESP32 in theory) but needs a nested HAFAS `svcReqL`/`StationBoard` body and parsing of index-referenced `common`/`jnyL` structures — much heavier. Use only for KVB-native features. `aid` is community-extracted and can rotate.
- **`*.transport.rest`** (hosted hafas-client, 100 req/min): the public instances wrap **Deutsche Bahn**, which doesn't reliably return KVB tram boards; no public `kvb.transport.rest`. Would require self-hosting. Skip.
- **gtfs.de national GTFS-RT** (`realtime.gtfs.de/realtime-free.pb`): protobuf, whole-of-Germany — **not viable on ESP32**.

### Dead ends (don't use)
- KVB Open Data `data.webservice-kvb.koeln` → static stops/elevators only, **no departures** (useful only to cross-check stop names: `/service/opendata/haltestellen/json`).
- KVB `/qr/{id}/` HTML scrape → now returns the homepage; older KoelnAPI/kvb-api/kvbabfahrtsmonitor scrapers are **stale**.
- `efa.vrs.de` → NXDOMAIN; `www.vrs.de` DM paths → 404. VRS official open data requires a signed agreement (email api@vrs.de) and forbids "Serienabfragen" (automated polling) — wrong fit for a hobby ESP32.

**Caveat:** `efa.vrr.de` is a civic/third-party endpoint, widely used by open-source tools but with **no SLA**; could change or throttle. For a fully sanctioned/production path, register with VRS (api@vrs.de) — the on-device code is identical, only host/credentials change.

**Sources:** derf `Travel-Status-DE-VRR` (EFA.pm) + `finalrewind.org/interblag/entry/efa-json-api/`; Mentz "EFA JSON API 2.9" PDF (`mobidata-bw.de/.../EFA_JSON_API_Training_EN_2.9.pdf`); `public-transport/transport-apis`; `public-transport/hafas-client` kvb profile; `SDS1234/EFA-Endpoints`; VRS OpenData pages; live testing 2026-06-25.

---

## 3. Dev stack

- **Toolchain: PlatformIO in VS Code** (not Arduino IDE — global `User_Setup.h` edits are the #1 CYD blank-screen cause; PlatformIO keeps display config as per-project `build_flags`). ESP-IDF is the wrong altitude here.
- **Graphics: TFT_eSPI** (not LVGL) for this mostly-static, text-heavy board on a no-PSRAM WROOM. Lean, fast, built-in smooth fonts + a font-conversion toolchain. Use **per-row Sprites** for flicker-free refresh. LVGL is overkill (widget tree/event loop/RAM tuning) unless the UI becomes animated/interactive. Adafruit_GFX is slower with weaker font tooling.
- **Custom fonts:** Bodmer's "Create_Smooth_Font" (Processing) → embed as header/`.vlw`. Subset to Latin + digits + `: + Min sofort äöüÄÖÜß`.
- **Networking:** `WiFiClientSecure` + `HTTPClient`; TLS via `setInsecure()` (quick start) or `setCACertBundle()` (robust, ~64 KB flash, needs a larger app partition). **ArduinoJson v7** with **streaming (`http.getStream()`) + Filter** is mandatory here, plus `http.useHTTP10(true)` to dodge chunked encoding.
- **Time:** `configTzTime("CET-1CEST,M3.5.0/2,M10.5.0/3", ...)` → DST-correct Berlin local time; guard `getLocalTime()` until synced. (Needed only for the header clock; departures use the server's `countdown`.)
- **Credentials:** hardcoded `secrets.h` (git-ignored) per decision; WiFiManager captive portal is the alternative if you later distribute binaries.
- **Web flashing verdict:** **ESP Web Tools** is great for *distributing* your finished custom firmware (browser flash + Improv WiFi; Chrome/Edge desktop only, HTTPS page) — not a dev workflow. **Arduino Cloud** and **ESPHome** are poor fits for a bespoke departure UI (ESPHome is YAML/Home-Assistant-centric; reshaping nested transit JSON in YAML/lambdas is harder than ~15 lines of ArduinoJson).
- **⚠️ Avoid the widely-copied esp32s.com config** — it sets `BOARD_HAS_PSRAM` (wrong; basic CYD has none → boot loops) and feeds the **touch** pins (39/32/25) as the **TFT** pins (→ blank/garbled). Use the verified pin map.

**Library versions (≈ mid-2026):** TFT_eSPI ^2.5.43 · ArduinoJson ^7.4.3 · XPT2046_Touchscreen (GitHub master) · WiFiManager ^2.0.x (optional) · StreamUtils (optional, for chunked).

**Sources:** Random Nerd Tutorials (CYD-in-VS-Code, HTTPS, NTP/DST); Bodmer/TFT_eSPI; ArduinoJson v7 docs (HTTPClient + Filter); Espressif system-time docs; tzapu/WiFiManager; ESP Web Tools; ESPHome LVGL docs.

---

## 4. DFI design (how the real boards look)

**Two generations:**
- 🟠 **Classic amber dot-matrix** — orange chars on black ("orangefarbene Buchstaben auf schwarzem Hintergrund"); still in outlying districts. Columns: line | destination | countdown minutes; small header with stop/clock; 2–4 rows on platform pylons.
- 🔵 **Modern color LCD** (since ~2021, ~450 new DFI) — **blue/white KVB design**: white text on near-black/dark-navy with **red** brand/urgent accents; 6–16 lines; the big Hbf board shows the **next 7**.

**Departure conventions (both):**
- **Countdown minutes** ("KVB-Minute") are primary, not clock time.
- Imminent → the literal word **`sofort`** (not `0`). ✅ (KVB blog)
- **Delay behavior:** the minute value **freezes** rather than ticking to 0 until the vehicle moves.
- In route/connection views, line numbers are **red for immediate transfers, black for later** — confirming red = "act now" accent.

**Colors (hex):**
- Amber theme: BG `#000000`; text `#FF8C00`–`#FFA000` (use `#FF9500`); dim `#B36A00`.
- Modern theme: BG `#0A1A2F` (or `#001A33`); text `#FFFFFF`; secondary `#B8C2CC`; **KVB red `#E2001A`** (header/urgent).
- **Line 9 official color = `#F39087`** (salmon/coral) — read directly from the official `Stadtbahn Köln line 9.svg` (white bold numeral, rounded-rect badge). Network-map tone variant `#F7956B`. ✅
- Other line colors (**reference only — v1 hard-codes line-9 salmon; do NOT build a line→color map**): 1 `#E21F26`, 3 `#F29FC5`, 4 `#F172AC`, 7 `#F28B52`, 9 `#F39087`, 12 `#95C13D`, 13 `#AA856C`, 15 `#53AE47`, 16 `#00ACA9`.
- **KVB brand red ≈ `#E2001A`** (line-1 icon `#E21F26`). Corporate sans is a humanist/DIN-style face; **exact licensed font not public**.

**Badge shape:** rounded rectangle, line-color fill, bold **white** centered numeral (the line-9 SVG uses Carlito-Bold for its export — just use any clean bold sans on-device).

**Embedded UI spec (landscape 320×240):** header (~36 px, stop + clock) + 4 rows (~50 px). Per row: badge x=10 w=46 h=34 r=8 (salmon fill, white `9`); destination x=66 bold, ellipsized to ~190 px; minutes right-aligned x=312 bold (`sofort` in red). Portrait 240×320 (header 40 px + 5 rows × 52 px) is **non-normative** — BUILD_PROMPT fixes v1 as **landscape 320×240, 4 rows**. Fonts: v1 generates a **GFXFF** font headlessly covering umlauts at their **Latin-1** codepoints and converts API UTF-8→Latin-1 before drawing (anti-aliased smooth `.vlw` fonts → phase 2); **must include ä/ö/ü/ß**, or use the de-accent fallback.

**Uncertain:** exact modern-TFT background hex and the licensed KVB corporate font are not officially published (approximations above are well-corroborated); the line-9 `#F39087` is hard-verified from vector source.

**Sources:** official line-9 SVG on Wikimedia Commons (`File:Stadtbahn_Köln_line_9.svg`); combined `KVB Linien 1 7 9.svg`; KVB blog "Das Geheimnis der KVB-Minute"; KVB FAQ Infosysteme; invidis / WZ / t-online on the DFI rollout; bahninfo.de (KVB CD/red); de.wikipedia Stadtbahn Köln.

---

## 5. Existing projects / references
- **CYD platform:** `witnessmenow/ESP32-Cheap-Yellow-Display` (canonical config), `rzeldent/esp32-smartdisplay` (auto-config LVGL baseline).
- **EFA/VRS clients (for request/response shape):** `derf/Travel-Status-DE-VRR` (Perl, authoritative EFA params).
- **KVB HAFAS:** `public-transport/hafas-client` (`p/kvb` profile — endpoint + AID).
- **Stale/historical (don't rely on):** `KoelnAPI/kvb-api`, `weberius/kvbabfahrtsmonitor`, `philippst/lametric-kvb`, `schienenliebe/*` (dormant).

---

## 6. Top caveats (carry into the build)
1. **Display driver unconfirmed** until flashed (ILI9341 vs ST7789) — keep it a one-flag switch; Phase 0 resolves it.
2. **No PSRAM** — no full-screen buffers; filter the JSON.
3. **`efa.vrr.de` has no SLA** — poll gently; keep last-good data on failure; VRS-registered path is the sanctioned alternative.
4. **`delay` semantics (CORRECTED):** absent → scheduled-only; **`-9999` → cancelled (drop it)**, not "no realtime"; else integer minutes. Add `realtimeTripStatus` to the filter to catch `TRIP_CANCELLED`. Also guard `departureList == null`, non-200 / non-JSON / error-block-200 responses (soft-fail, keep last-good).
5. **Times in rapidJSON are UTC** — avoided entirely by using classic JSON `countdown`.
6. **CH340 macOS driver approval** can be needed (Privacy & Security + reboot).
7. **Fonts need German glyphs**; derive RGB565 via `color565()` from hex.
