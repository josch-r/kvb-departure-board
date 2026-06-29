# KVB Departure Board — Status & Learnings

**Last updated:** 2026-06-29
**Status:** ✅ **Backend verified working end-to-end on hardware** — WiFi connects, the live KVB API is fetched and parsed, and **6 line-9 departures are published** to the display (confirmed via serial). Pending: final on-device *visual* confirmation (colors / umlaut glyphs / clock / long-press theme toggle).

A wall-mounted ESP32 "Cheap Yellow Display" (CYD) showing live KVB Stadtbahn **line 9 at Weyertal** (both directions), styled like the official DFI boards, architected to grow into a multi-app dashboard.

**Companion docs**
- `BUILD_PROMPT.md` — authoritative build spec (v2, review-hardened).
- `RESEARCH.md` — research dossier: verified API, hardware pin map, sources, caveats.
- `README.md` — human bring-up checklist (flash commands + on-device acceptance).
- `status.md` — this file: journey + learnings + current state.

---

## Current state
- **Hardware:** ESP32-2432S028R CYD, **dual-USB variant → ST7789** driver. Flashed/connected over **USB-C** (`/dev/cu.usbserial-110`, CH340; no macOS driver needed).
- **Build:** green for `cyd_st7789` (this unit), `cyd_ili9341` (fallback), `native` (**15/15** unit tests). Flash **81.7%**, RAM **15.1%** — healthy headroom.
- **On device:** boots, fonts cover umlauts, **WiFi connects (2.4 GHz)**, fetches EFA, parses, publishes 6 departures. Heap ~200 KB free even with TLS.
- **Pending:** visual confirmation of the rendered screen (see `README` §12.B).

---

## How we got here (timeline)
1. **Research** — 5 parallel web-research agents (KVB/VRS API, CYD hardware, dev stack, DFI design). EFA endpoint verified live (2026-06-25).
2. **Requirements grill** → decisions on scope, themes, orientation, behavior.
3. **Spec authored** — `BUILD_PROMPT.md` + `RESEARCH.md`.
4. **Adversarial review** — 5 review agents found ~8 real blockers (font generation gap, blocking fetch, cancelled-trip handling, under-specified contracts, toolchain assumptions…). Spec revised to **v2**.
5. **Key decisions** — *Balanced* scope (both themes + touch-to-wake + quiet hours; defer Settings UI / tap-zone nav / smooth fonts to phase 2); *agent-generated real font*.
6. **Toolchain** — PlatformIO installed into an isolated venv (`~/.platformio/penv`).
7. **Stage 1 (foundation)** — one agent scaffolded contracts + config + themes + real Public Sans GFXFF fonts + stubs. Fixed 3 compile bugs + 1 wrong test → all green.
8. **Stage 2 (implementation)** — dynamic Workflow: 3 parallel module groups → integrate → verify. All targets green, 15/15 tests, zero rework needed.
9. **Flash + bring-up** — flashed over USB-C; fixed upload baud; diagnosed WiFi over serial; fixed 5 GHz→2.4 GHz and the Content-Type quirk → **live departures**.

---

## Most important learnings

### Hardware / flashing
- **This board is the dual-USB CYD2USB → ST7789** (two USB ports = ST7789 + `TFT_BGR`, *not* ILI9341). Flash `cyd_st7789`; `cyd_ili9341` is fallback-only.
- **Upload at 921600 baud fails** on this USB-C link (`invalid head of packet / serial noise`). Use **115200** (reliable, ~75 s for 1.08 MB). esptool connected and ID'd the chip fine — only the high *write* baud failed.
- **Serial capture must reset the board correctly.** A naive port-open held the ESP32 in reset → blank log. A DTR/RTS **reset-to-run pulse** (IO0 high, pulse EN) is needed to catch the boot log.

### Firmware / C++ / PlatformIO
- **C++ const-linkage gotcha:** a namespace-scope `const` (e.g. the generated `const GFXfont …`) defaults to *internal* linkage, so other translation units can't link it. Fix: include the `extern`-declaration header **before** the definitions so they take external linkage.
- **PlatformIO `[env]` is global** — applied to *every* environment. Putting ESP32-only keys (`board`, `framework`) there breaks a `native` host-test env (`Unknown board ID 'esp32dev'`). Put them in a base section the device envs `extends`.
- **`pio test` does not compile `src/`** unless `test_build_src = yes`.
- **Fonts generated headlessly:** real GFXFF fonts with German umlauts via Adafruit `fontconvert` (no GUI), glyph range `0x20–0xFF` (umlauts at their Latin-1 codepoints). API UTF-8 → Latin-1 before drawing. No de-accent fallback needed.

### Networking / API
- **ESP32 is 2.4 GHz-only.** It physically cannot join a 5 GHz network — a "…5G" SSID will sit on "connecting" forever. **Use the 2.4 GHz SSID.** (The scan diagnostic confirmed the radio saw the 2.4 GHz SSID at −54 dBm.)
- **EFA classic `outputFormat=JSON` returns valid JSON but mislabels Content-Type as `text/html`.** Do **not** gate on Content-Type — let the JSON parser be the validity guard. This was the final bug between "WiFi connected" and "departures on screen."
- **The UI shows `Verbinde…` until the first *data*, not just until the WiFi link** — so a connected-but-fetch-failing board looks identical to "still connecting." (A richer status enum distinguishes these — phase 2.)
- EFA `efa.vrr.de/vrr/XML_DM_REQUEST` (classic JSON) gives a precomputed, delay-adjusted `countdown` → no on-device date math. Cancelled trams arrive as `realtimeTripStatus=TRIP_CANCELLED` / `delay="-9999"` and are flagged + shown struck-through with "Entfällt".

### Process
- **Research → adversarial review → staged build** paid off: review caught real blockers before any code existed; the staged foundation gave a green baseline; the compile gate + serial diagnostics caught the rest fast.
- **The compile/test gate is the safety net** — every build-phase bug surfaced as a compile/link/test failure, not a silent runtime issue. The two genuinely runtime issues (WiFi band, Content-Type) required on-device serial to find — so cheap, reliable serial diagnostics are worth their weight.

---

## Architecture (brief — see `BUILD_PROMPT` §6)
- PlatformIO + Arduino (`espressif32@6.9.0`, no PSRAM) + TFT_eSPI + ArduinoJson v7.
- Multi-app framework: `IScreen` + `ScreenManager` (v1 registers one screen: `DepartureScreen`).
- `DepartureService`: FreeRTOS task on **core 0** (WiFi state machine + HTTPS fetch + stream-parse) publishing a mutex-guarded snapshot via `IDepartureProvider`; the UI loop never blocks on the network.
- `Clock` (NTP/Europe-Berlin), `PowerManager` (LEDC backlight, quiet hours, touch-to-wake), `Touch` (XPT2046 on VSPI; raw long-press → theme toggle), `Settings` (NVS).
- Two themes (Modern default, Amber) via `color565`.

---

## Known issues / caveats
- Pre-data UI states collapse to `Verbinde…` (frozen `IDepartureProvider` can't distinguish connecting / no-WiFi / fetch-failed).
- Modern theme matches the real KVB DFI sign: two-tone navy **zebra-striped** background, all-white text, **no colored badge** (plain white "9"), `Sofort`/`N Min` right-aligned. Fonts halved from the original 18/22/24/28 (line "9" ~14 pt). Ellipsis uses ASCII dots. Destination labels are short KVB names (Sülz / Heumarkt / Königsforst). Amber theme unchanged.
- Benign build warning: TFT_eSPI `TOUCH_CS pin not defined` — intentional (XPT2046 runs on its own VSPI bus).
- Flash at **~77%** of the default app partition (dropped after halving the fonts) — fine for v1, but adding apps/fonts may need a `huge_app` partition (drops OTA).

---

## Next steps
1. **Confirm the on-device visual** — colors, `Sülz`/`Königsforst` glyphs, clock, long-press theme toggle + reboot persistence (`README` §12.B).
2. **Cleanup pass** — temp WiFi scan already removed; fold the Content-Type fix and the 2.4 GHz / 115200-baud notes into `BUILD_PROMPT`/`RESEARCH`; keep the `status=%d` timeout log.
3. **Phase 2** — on-screen Settings app + tap-zone navigation (needs touch calibration), anti-aliased smooth fonts, distinct WiFi/error states, more apps (weather, calendar…); consider a `huge_app` partition for growth.

> WiFi credentials live **only** in the git-ignored `secrets.h`. Remember: the ESP32 needs the **2.4 GHz** SSID, not the 5 GHz band.
