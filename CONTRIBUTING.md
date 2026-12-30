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
| `firmware/src/network`, `web/setup.html` | joining the Wi-Fi, and the setup network with its page |
| `firmware/src/update` | installs a file sent from Settings |
| `firmware/src/model.h` | registers and limits of the RK6006 |
| `web/src/state` | what the board tells the page, and changes that wait to be applied |
| `web/src/panels`, `styles` | the parts of the page |
| `web/src/text/en.ts` | every text on the page |

The page is Preact and TypeScript. Vite builds it into one file, and `pio run` packs that into the firmware.

## Output rules

Changes must keep these:

- Only the output button, the supply's own key or an explicit `OUTP ON` switches the output on.
- A restart with the output on, a lost link, a setting the supply doesn't take, or a firmware update switches it off.
- Nothing on the setup network can reach the supply. While that network has no password, nobody can.
- A command line with any mistake in it is refused as a whole and changes nothing.

## Working on the page

Run these in `web/`, after `npm ci`:

- `npm run dev`: the page with a simulated supply
- `BOARD=riden.local npm run dev`: the page with a real board
- `npm run demo`: one file with the simulated supply, `web/dist-demo/index.html`

## Checks

GitHub runs the first three on every push. No hardware is needed for them.

- `pio test -e native`: output rules and commands
- `npm test` in `web/`: types and logic of the page
- `python3 web/test/run.py`: the whole page in headless Chrome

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
