# Third-party notices

This project is MIT-licensed (see [`LICENSE`](./LICENSE)). It bundles or depends
on the following third-party components, each under its own license:

| Component | Where | License |
|---|---|---|
| **Public Sans** (font) | `tools/PublicSans-*.ttf`, generated headers in `src/fonts/` | [SIL Open Font License 1.1](https://github.com/uswds/public-sans/blob/develop/LICENSE.md) |
| **Adafruit `fontconvert`** | `tools/fontconvert.c`, `tools/gfxfont.h` | BSD / MIT (Adafruit GFX) |
| **TFT_eSPI** | pulled by PlatformIO | MIT / FreeBSD |
| **ArduinoJson** | pulled by PlatformIO | MIT |
| **XPT2046_Touchscreen** | pulled by PlatformIO | MIT |

Live departure data is provided by the public **EFA / VRR** endpoint
(`efa.vrr.de`). It requires no API key. Respect the operator's terms and keep
polling intervals reasonable.
