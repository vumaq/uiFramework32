# uiFramework32

What the settings pages of [weather32](https://github.com/vumaq/weather32), valve32 and valveDisplay32 share, kept in
one place: change it here, and each project takes the change when it next updates its `uiFramework32` submodule.

| | |
|---|---|
| `web/ui.css` | The look: colours, fields, buttons, cards, switches, toasts (Tailwind v4). A project's `web/page.css` imports it. |
| `web/ui.js` | `$`, `esc`, `toast`, `post`, `seg`; the eye buttons on password boxes; the section list; and whole sections: `firmware({...})` (with what's new in the last 3 releases), `wifi({...})` (the home network and the setup network's password) and `place({...})` (the town search). |
| `tools/uipage.py` | Builds a project's pages (with the CSS and scripts inside) into a gzipped header for its firmware. |
| `tools/release.sh` | Builds a release locally and publishes it on the project's public releases repo (a project's own `tools/release.sh` sets the name, board and repo). |
| `tools/screenshot.py` | Saves what's on a board's screen as a PNG, over USB serial. |
| `tools/uifonts.py` | A board's fonts (Inter, anti-aliased) as a C header, including the setup screen's. |
| `tools/make_zones.py` | Builds `src/ui32_zones.h`, the time zones. |
| `src/ui32_updater.h` | Firmware updates from GitHub releases, rolling back a version that keeps restarting, the release notes, the `/api/update` and `/api/notes` routes, and telling a USB flash from an update (`flashedOverUsb`). |
| `src/ui32_setup.h` | The setup network (192.168.4.1, every other address leading to the page) and joining the home Wi-Fi: `/api/scan`, `/api/wifi`, `/api/status`, `/api/appass`. |
| `src/ui32_appass.h` | The setup network's own password: made up by the board (and shown on its screen), or typed on the page (never shown; a USB flash replaces it). |
| `src/ui32_places.h` | `/api/places` (Open-Meteo's town search) and each time zone's POSIX rule. |
| `src/ui32_power.h` | The AXP2101 power chip: USB power in, battery connected, charging, how full. The top line shows the battery when running off it. |
| `src/ui32_screen.h` | The screen settings every board has: dimmer at night between two hours, and going dark when left alone (`SLEEP_CHOICES`: 1, 2, 5, 10, 30 min or never), plugged in and on battery each with their own (`sleepNow`, as Windows has), and `BrightPreview`: with the settings page open, the screen shows the brightness being set (the night's for 5 s after that changes). |
| `src/ui32_hold.h` | The 3 second hold that opens a board's settings: past a tap the screen fades to a fifth as it's held, so you know it's counting, then it fires. What it then does is up to the project. |
| `src/ui32_panel.h` | The Waveshare ESP32-S3-Touch-AMOLED-1.8's screen (`ui32_pins.h`): landscape, double buffered, sent from core 0 while core 1 draws; screenshots. |
| `src/ui32_font.h`, `src/ui32_text.h` | Anti-aliased text, and the setup network's screen (`drawSetupScreen`). |

The `src` headers make an Arduino library (header only).

## In a project

```sh
git submodule add https://github.com/vumaq/uiFramework32 uiFramework32
```

- `web/page.css`: `@import "tailwindcss" source(none); @source "./page.html"; @import "../uiFramework32/web/ui.css";`
  then the project's own colours and styles.
- Each page: `<link rel="stylesheet" href="page.css">`, an empty `<section class="card" id="s-fw"></section>`, and
  `<script src="ui.js"></script>` before its own script, which calls
  `firmware({name: 'valve32', repo: 'vumaq/valve32-releases', hint: '...'})`.
- `tools/make_page.py` calls `uipage.build(...)`.
- Its sections: empty `<section class="card" id="s-wifi"></section>` (and `s-place`), filled by `wifi({...})` and
  `place({...})`; its `fill()` calls `wifiFill(S)` and `placeFill(S)`.
- Its `updater.h` sets `UI32_NAME`, `UI32_REPO`, `UI32_NVS`, `UI32_LOG`, `UI32_CORE` and includes `<ui32_updater.h>`;
  its web server calls `updater::routes(server)`.
- Build with `arduino-cli compile --library uiFramework32 ...`. It needs, at the versions the boards are built and
  tested with: the ESP32 core 4.0.0 (`arduino-cli core install esp32:esp32@4.0.0`), ArduinoJson 7.4.3, and for a
  screen GFX Library for Arduino 1.7.0 (`arduino-cli lib install ArduinoJson@7.4.3 "GFX Library for Arduino@1.7.0"`).

Taking a change: `git submodule update --remote uiFramework32`, rebuild the pages, check them, commit. Each project
records which uiFramework32 it was built with, so a change here never reaches a release unchecked.

Clone a project with `git clone --recurse-submodules`, or run `git submodule update --init` after.

## USB serial commands every board has

The same letter does the same thing on each board (115200 baud, one command a line). A board adds its own for what
only it does, with letters not used here; `R` is valve32's (it waters), so no other board uses it.

| Command | What it does |
|---|---|
| `?` | Status |
| `S` | Send a screenshot (`tools/screenshot.py out.png`); boards with a screen |
| `T<x>,<y>[,<ms>]` | A finger there for 150 ms (or that long: `T200,180,3500` is the 3 s hold); boards with a screen |
| `A` | Open the setup network, as the 3 s hold does |
| `P` | A new password for the setup network (a screen shows it) |
| `J<network><tab><password>` | Save the Wi-Fi and restart |
| `X` | Forget every setting and restart |
| `V` / `U<url>` | Check GitHub for an update / install the firmware at that address |
| `Q` | Restart |
