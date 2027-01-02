# Contributing

Reports from real hardware help most. Please include the supply's model, its firmware version (at the bottom of the
page) and what you did. Leave out the serial number and your Wi-Fi details.

## Layout

| | |
|---|---|
| `firmware/src/supply` | talks to the supply (Modbus) |
| `firmware/src/control` | decides when the output is on: safety rules, auto-off, sequences |
| `firmware/src/scpi` | the commands that the page and scripts use |
| `firmware/src/http`, `port` | the web server, and SCPI on port 5025 |
| `firmware/src/network`, `web/setup.html` | joining the Wi-Fi, the board's own network and its setup page |
| `firmware/src/update` | installs a file sent from Settings |
| `firmware/src/model.h` | the registers, and the limits of each model |
| `web/src/state` | what the board tells the page, and changes that wait to be applied |
| `web/src/panels`, `styles` | the parts of the page |
| `web/src/text/en.ts` | every text on the page |

The page is Preact and TypeScript. Vite builds it into one file, and `pio run` packs that into the firmware.

## Output rules

Changes must keep these:

- Only the output button, the supply's own key or an explicit `OUTP ON` switches the output on.
- A restart with the output on, a lost link, a setting the supply doesn't take, or a firmware update switches it off.
- A command line with any mistake in it is refused as a whole and changes nothing.

## Building the firmware

Install [PlatformIO](https://platformio.org/install/cli) and [Node.js](https://nodejs.org) 22.12 or newer. Disconnect the board
from the supply, connect it over USB and run:

```sh
git clone https://github.com/Fyfar/riden-panel.git && cd riden-panel
pio run -t upload
```

This is for an ESP8266. For an ESP32-C3 it is `pio run -e esp32c3 -t upload`, for an ESP32-S3 `-e esp32s3`. If that misses `intelhex`, install it with
`pip` in the Python that PlatformIO uses. What differs between the chips is in `firmware/src/board.h`.

`pio run` alone leaves the file for **Update from a file** in `.pio/build/esp8266/firmware.bin`, and with `-e esp32c3` or `-e esp32s3` in the folder of that name. If you have a `secrets.h`,
that file contains your passwords, so don't share it.

## Working on the page

Run these in `web/`, after `npm ci`:

- `npm run dev`: the page with a simulated supply
- `BOARD=riden.local npm run dev`: the page with a real board
- `npm run demo`: one file with the simulated supply, `web/dist-demo/index.html`

## Checks

GitHub runs these for every pull request, and all of them have to pass before it can be merged. No hardware is needed.

- `pio test -e native`: output rules and commands
- `pio check -e esp8266 -e esp32c3 -e esp32s3 --skip-packages`: code quality of the firmware (cppcheck)
- `pio run -e esp8266 -e esp32c3 -e esp32s3`: has to build without warnings
- `npm test` in `web/`: types and logic of the page
- `npx fallow` in `web/`: unused code, duplicates and functions that have grown too complex
- `python3 web/test/run.py`: the whole page in headless Chrome
- `ruff check` and `actionlint`: the Python scripts and the workflows

These need a real board. Run them from the project folder:

- `python3 tools/check_board.py <ip>`: settings and memories. Never switches the output on.
- `python3 tools/check_port.py <ip>`: requests from other websites, and SCPI connections. Never switches the output on.
- `python3 tools/check_update.py <ip> .pio/build/esp8266/firmware.bin`: damaged, interrupted and good updates. Never
  switches the output on, restarts the board.
- `python3 tools/check_load.py <ip>`: speed and free memory with several clients
- `python3 tools/check_output.py <ip> --nothing-connected`: the output rules. **Switches the output on, so disconnect
  everything first.**

## Updating over Wi-Fi

Settings installs a firmware file. To upload straight from PlatformIO, copy `firmware/include/secrets.example.h` to
`secrets.h`, choose an update password there and put the same one in `ota.ini`:

```ini
[env:ota]
upload_flags = --auth=your OTA_PASS
```

Then run `pio run -e ota -t upload`. An update switches the output off.

## Making a release

1. Run the checks for a real board, the one with the output included.
2. Change `PANEL_VERSION` in `firmware/src/main.cpp` and merge that.
3. Publish a release on GitHub with a new tag, such as `v0.1.0`. GitHub then tests and builds that version, adds the
   firmware to the release and updates the [installer](https://fyfar.github.io/riden-panel/). Pushes to `main` change
   neither. The page is in `installer/`.
