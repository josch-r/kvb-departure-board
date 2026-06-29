<div align="center">

# 🚊 KVB Departure Board

### A wall-mounted, real-time Cologne tram departure board on a $10 ESP32 display

Live departures for **KVB line 9 at Weyertal** — both directions, refreshed every ~45 s,
styled like the official KVB DFI signage — running on an **ESP32-2432S028R "Cheap Yellow
Display" (CYD)**.

[![Platform](https://img.shields.io/badge/platform-ESP32-000?logo=espressif&logoColor=white)](https://www.espressif.com/)
[![Framework](https://img.shields.io/badge/PlatformIO-Arduino-orange?logo=platformio&logoColor=white)](https://platformio.org/)
[![Display](https://img.shields.io/badge/display-CYD%20ST7789-yellow)](#hardware)
[![Tests](https://img.shields.io/badge/native%20tests-15%2F15-brightgreen)](#run-the-host-side-tests)
[![License](https://img.shields.io/badge/license-MIT-blue.svg)](./LICENSE)

<sub>All on-screen text is German. Real Public Sans GFXFF font (0x20–0xFF) so `Sülz`,
`Königsforst`, `sofort` render with correct umlauts — no de-accent fallback.</sub>

<br>

<img src="docs/board.svg" alt="KVB departure board preview" width="640">

<sub>☝️ Placeholder mock — swap <code>docs/board.svg</code> for a real photo of your board.</sub>

</div>

---

## ✨ Features

- **Live & real-time** — fetches the public EFA/VRR endpoint (no API key), shows the soonest
  4 line-9 departures in both directions with `<n> Min` or `sofort` when imminent.
- **Looks like the real thing** — two-tone navy zebra-striped board matching KVB's DFI signs.
- **Two themes** — 🔵 *Modern* (default) and 🟠 *Amber*. **Long-press anywhere (≥1.5 s)** to
  toggle; the choice persists across reboots (stored in NVS).
- **Graceful by design** — on network loss the last good departures stay on screen with a
  small "stale" dot; it recovers automatically. The screen is **never** blanked unexpectedly.
- **Quiet hours + touch-to-wake** — dims/off overnight; any touch wakes it for ~30 s. The
  wake-tap is swallowed so it doesn't also flip the theme.
- **Cancelled trams handled** — kept in their slot, destination struck-through, "Entfällt"
  instead of a countdown.
- **Non-blocking** — the HTTPS fetch runs on a dedicated FreeRTOS task pinned to core 0, so
  touch stays responsive and the watchdog stays fed.
- **Tested** — the pure departure parser has host-side unit tests (15/15), runnable without
  any hardware.

---

## 🛠 Hardware

| Item | Detail |
|---|---|
| **Board** | ESP32-2432S028R "Cheap Yellow Display" (CYD) — ESP32-WROOM-32, no PSRAM |
| **This unit's variant** | **dual-USB (micro + USB-C) → ST7789** panel, `TFT_BGR` |
| **Fallback variant** | single-USB → ILI9341 panel (use the `cyd_ili9341` build env) |
| **Display** | 2.8" 240×320 SPI TFT + XPT2046 resistive touch |
| **Flashing** | via the **USB-C** port (CH340 serial). On macOS the port shows as `/dev/cu.usbserial-*` |

> **Two USB ports = ST7789.** If you flash `cyd_st7789` and the screen is blank or colors look
> photo-negative, you have the other panel — flash `cyd_ili9341` instead. You switch panels
> purely by choosing the build env; **do not** edit build flags.

---

## 🚀 Quick start

### 1. Prerequisites

- [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html). If you
  installed it into the standard venv, the binary lives at `~/.platformio/penv/bin/pio` (it may
  not be on your `PATH` — invoke it by full path, or `pip install platformio` to get `pio`
  globally). All commands below assume `pio` is reachable.
- A USB-C cable.
- **macOS:** a CH340 driver. Recent macOS has it built in; otherwise install WCH
  [`ch34xser_macos`](https://www.wch.cn/downloads/CH34XSER_MAC_ZIP.html) v1.7+ and approve it in
  **System Settings → Privacy & Security**.

### 2. Clone & add your WiFi credentials

```sh
git clone https://github.com/<your-username>/kvb-departure-board.git
cd kvb-departure-board

# secrets.h is git-ignored — create it from the template and fill in real values:
cp include/secrets.example.h include/secrets.h
$EDITOR include/secrets.h        # set WIFI_SSID and WIFI_PASSWORD
                                 # ($EDITOR not set? use: open -e include/secrets.h, or just edit it in your IDE)
```

> A fresh clone has **no** `secrets.h` — this copy step is required. Skip it and the build
> fails with a missing-`secrets.h` error.

> ⚠️ **The ESP32 is 2.4 GHz-only.** It cannot join a 5 GHz network — a `…5G` SSID will sit on
> "connecting" forever. Use your **2.4 GHz** SSID.

### 3. Build

```sh
pio run -e cyd_st7789
```

Expect `SUCCESS` (Flash ~82%, RAM ~15%).

### 4. Flash (over the USB-C port)

```sh
# find your serial port first:
ls /dev/cu.usbserial-*

pio run -e cyd_st7789 -t upload --upload-port /dev/cu.usbserial-110
```

> Upload speed is pinned to **115200** — `921600` causes "invalid head of packet" on this
> USB-C link.

### 5. Watch it boot (optional)

```sh
pio device monitor -b 115200
```

You should see `[KVB] boot`, `fonts cover umlauts (>=0xFC): yes`, a WiFi-connect line, then
`published N departures`. Exit the monitor with `Ctrl-]`.

**Blank screen or wrong colors?** You have the ILI9341 panel — re-flash the fallback env:

```sh
pio run -e cyd_ili9341 -t upload --upload-port /dev/cu.usbserial-110
```

---

## 🎛 Configuration

All in [`include/config.h`](./include/config.h):

| Setting | Default | What |
|---|---|---|
| `ROTATION` | `1` | Set to `3` if the display is mounted upside-down |
| `QUIET_START_H` / `QUIET_END_H` | `23` → `6` | Quiet-hours window |
| `QUIET_MODE` | `QUIET_DIM` | `QUIET_DIM` vs `QUIET_OFF` overnight |

Want a different stop or line? The stop name and line filtering live in the source — see
`DepartureScreen` / `DepartureService` and [`RESEARCH.md`](./RESEARCH.md) for the EFA request
format.

---

## 🧪 Run the host-side tests

The pure `parseDepartures()` logic is tested on your computer — no board required:

```sh
pio test -e native
```

Expect **15/15 PASSED** (includes cancelled-trip fixtures, which must survive parsing and be
flagged `cancelled`).

---

## 📁 Project layout

| Path | What |
|---|---|
| `include/` | Frozen interface contracts + `config.h` + `secrets.h` (git-ignored) |
| `include/secrets.example.h` | Template — copy to `include/secrets.h` |
| `src/` | Module implementations (`Display`, `DepartureScreen`, `DepartureService`, `PowerManager`, `Touch`, `Clock`, `Settings`, `ScreenManager`, parser, helpers, `main.cpp`) |
| `src/fonts/` | Generated Public Sans GFXFF headers (0x20–0xFF, covers umlauts) |
| `tools/` | Adafruit `fontconvert` source + Public Sans TTFs to regenerate the fonts |
| `test/test_native/` | Host-side unit tests for the pure parser |
| `platformio.ini` | Two display envs (`cyd_st7789` / `cyd_ili9341`) + `native` test env |

---

## 🧠 Architecture & design notes

- **No PSRAM**, so there's no full-screen frame buffer — rows compose into one pre-allocated
  row-height Sprite.
- **HTTPS fetch on a dedicated FreeRTOS task pinned to core 0**; the UI loop never blocks on
  the network, keeping touch-to-wake responsive and the watchdog fed.
- **Backlight (GPIO 21) is owned by `PowerManager` via LEDC**, attached *after* `tft.init()`.
  `TFT_BL` / `TFT_BACKLIGHT_ON` are deliberately not defined so TFT_eSPI never fights the PWM.
- **Touch (XPT2046)** runs on its own VSPI bus via the pinned `XPT2046_Touchscreen` library —
  not TFT_eSPI's built-in touch. (You'll see one harmless build warning, `TOUCH_CS pin not
  defined` — this is **expected and correct**; defining it would be wrong for this design.)
- **Real font, no fallback** — Public Sans GFXFF generated headlessly with Adafruit
  `fontconvert`, glyph range `0x20–0xFF`. API UTF-8 is converted to Latin-1 before drawing, so
  umlauts land at their Latin-1 codepoints with no de-accenting.
- **EFA quirk** — the classic `outputFormat=JSON` endpoint returns valid JSON but mislabels the
  Content-Type as `text/html`. The firmware does **not** gate on Content-Type; the JSON parser
  is the validity guard.

Deeper docs: [`BUILD_PROMPT.md`](./BUILD_PROMPT.md) (authoritative build spec),
[`RESEARCH.md`](./RESEARCH.md) (verified API + hardware pin map + sources), and
[`status.md`](./status.md) (build journal + learnings).

---

## ✅ On-device acceptance checklist

After flashing, tick these off (they need the physical board):

- [ ] **Driver/colors** — `cyd_st7789` shows a correct, non-inverted image (else `cyd_ili9341`).
- [ ] **Departures** — line 9 appears in **both** directions, soonest first, correct countdowns, `sofort` for imminent trams.
- [ ] **Glyphs** — `Sülz` / `Königsforst` render with no missing/▢ glyphs.
- [ ] **Clock** — header clock shows correct Berlin local time (hidden until NTP syncs).
- [ ] **Theme persistence** — long-press toggles the theme, and it survives a reboot.
- [ ] **Quiet hours / wake** — screen dims/off in the quiet window; a touch wakes it within ~200 ms; the first touch after a wake does not also toggle the theme.
- [ ] **Stale / recovery** — pull the network → stale dot appears, last data stays, no blank screen, no reboot; recovers when the network returns.

---

## 🐛 Troubleshooting

| Symptom | Fix |
|---|---|
| Screen blank / colors inverted | Wrong panel — flash `cyd_ili9341` |
| Stuck on `Verbinde…` forever | You're on a 5 GHz SSID — switch to 2.4 GHz; double-check `secrets.h` |
| Upload fails: "invalid head of packet" | Upload baud too high — it's pinned to 115200; replug the USB-C cable |
| No `/dev/cu.usbserial-*` port | Install the CH340 driver and approve it in Privacy & Security |
| Display upside-down | Set `ROTATION 3` in `include/config.h` and re-flash |
| Build warning `TOUCH_CS pin not defined` | Expected and correct — ignore it |

---

## 📜 License & credits

- Code: **MIT** — see [`LICENSE`](./LICENSE).
- Bundled **Public Sans** font is under the SIL Open Font License 1.1; other third-party
  components keep their own licenses — see [`NOTICE.md`](./NOTICE.md).
- Departure data: the public **EFA / VRR** endpoint (`efa.vrr.de`). No affiliation with or
  endorsement by KVB / VRR. Be a good citizen — keep polling intervals reasonable.

<div align="center">
<sub>Built with research → adversarial review → staged build. Pull requests welcome.</sub>
</div>
