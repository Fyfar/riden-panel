# RK6006 web panel

Control a Riden RK6006 bench supply from a browser, through an ESP8266 on its Bluetooth connector.
Work in progress, not released yet.

## Output rules

- The output goes on only when you press the output button (or its key on the supply). Nothing else switches it on.
- Running a sequence with the output off only approves it. It starts when you press the output button.
- Anything unusual switches the output off: the board restarting while it is on, a lost link to the supply,
  a setting the supply does not take, a firmware update.
- A command line with a mistake or an impossible value is refused as a whole: you get the error, nothing changes.
- The board can't act while it, or its link, is down. Set the supply's own over-voltage and over-current cutoffs.

The panel is meant for a home network you trust. Do not expose it to the internet.

## Scripts and lab software

SCPI over TCP, port 5025. Allow it in Settings first. Commands and examples: [docs/scpi.md](docs/scpi.md).

## The supply's keypad

The RK6006 locks its keypad while anything talks to it. "Unlock keypad" makes the board go silent; the keypad works after
about 5 seconds. Until you lock it again there are no readings, and the board can't switch anything off, so it is refused
while a sequence is running or approved, or auto-off guards a live output. "Switch output off" still works: it takes over first.

## Wiring (NodeMCU, 4 MB)

| Supply connector | ESP8266 |
|---|---|
| Rx | D4 |
| Tx | D7 |
| GND | GND |
| 5V | 5V |

Never connect USB and the supply's 5V at the same time. On the supply, set Interface to Bluetooth.

## Build

1. Copy `firmware/include/secrets.example.h` to `secrets.h` and fill it in.
2. `pio run -t upload` over USB. Later over Wi-Fi: `pio run -e ota -t upload`, with this in `ota.ini`:

   ```ini
   [env:ota]
   upload_flags = --auth=your OTA_PASS
   ```
3. Open http://rk6006.local/

## Checks

- `pio test -e native`: output rules, without hardware
- `npm test` in `web/`: types and logic of the page
- `python3 web/test/run.py`: the whole page in headless Chrome, against a simulated supply
- `python3 tools/check_board.py <ip>`: a real board; never switches the output on
- `python3 tools/check_port.py <ip>`: a real board; never switches the output on
- `python3 tools/check_output.py <ip> --nothing-connected`: the output rules on a real board; **switches the output on**
- `python3 tools/check_load.py <ip>`: a real board under load, with its free memory

## Working on the page

`web/` is Preact and TypeScript, built by Vite into one file that goes into the firmware. `pio run` builds it when needed (Node.js 22 or newer).

- `npm ci`, then `npm run dev` in `web/`: the page with a simulated supply, no hardware needed
- `BOARD=rk6006.local npm run dev`: the same with a real board
- `npm run demo`: one file with the simulated supply, `web/dist-demo/index.html`

| `web/src/` | |
|---|---|
| `state/supply.ts` | everything the board tells us, and sending commands |
| `state/draft.ts` | changed settings: when they apply at once and when they wait |
| `panels/`, `styles/` | the parts of the page |
| `text/en.ts` | every text |
