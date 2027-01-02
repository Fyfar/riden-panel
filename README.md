# Riden Panel

**Control your Riden bench power supply from a browser.** You install a small Wi-Fi board, an ESP8266 or ESP32-C3, inside the
supply, and it serves the panel to your computer, tablet or phone. You don't need an app or a cloud account, and it works
without internet.

[![Checks](https://img.shields.io/github/actions/workflow/status/Fyfar/riden-panel/checks.yml?branch=main&label=checks)](https://github.com/Fyfar/riden-panel/actions/workflows/checks.yml)
[![Release](https://img.shields.io/github/v/release/Fyfar/riden-panel?include_prereleases&label=release)](https://github.com/Fyfar/riden-panel/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-22c55e)](./LICENSE)
![Tested on: RK6006](https://img.shields.io/badge/tested%20on-RK6006-f59e0b)
![Stack: ESP8266 and ESP32-C3 · C++ · Preact · TypeScript](https://img.shields.io/badge/stack-ESP8266%20%2F%20ESP32--C3%20·%20C%2B%2B%20·%20Preact%20·%20TypeScript-3b82f6)

![Riden Panel in a browser: output button, voltage and current settings, presets and an operating point map on the left, large live readings and a trend chart with markers on the right, here with simulated values](./images/panel.png)

> [!IMPORTANT]
> **This firmware is for the Wi-Fi board, not for the supply.** The supply keeps its own firmware, unchanged. You have to
> install the board inside the supply and wire or solder it to the Bluetooth connector. Without it, the panel can't work.

> [!NOTE]
> This is an early version, tested on one RK6006 with an ESP8266, and with a real load only up to 1.5 A. Please set the supply's own voltage
> and current cutoffs.

## What it does

- Shows voltage, current and power in large digits, with charge and energy.
- Draws the last 30 minutes as a chart you can zoom. It marks when the output went on or off, reached the current limit (CC) or
  tripped, and shows average, lowest and highest values for the part you see.
- Measures time, charge and energy between two cursors. Press **Cursors** and drag A and B. On live readings, this pauses the chart.
- Logs for hours or days on the board, with the page closed. See [Logging](#logging).
- Saves the chart or a whole log as a CSV file for a spreadsheet.
- Sets voltage, current limit and both cutoffs. Type a value, step a digit, or drag the point on the map.
- Loads and saves the supply's own memories, M1 to M9.
- Switches the output off by itself after a set time or charge, or when the current drops.
- Runs sequences of up to 30 voltage and current steps, with slow ramps and pauses where the output is off. At the end the output turns off, stays on
  or the sequence repeats. It can also stop when the supply limits the current (CC).
- Runs sequences, auto-off and logs on the board, so you can close the page.
- Says the output is off only after a new reading from the supply shows it. If the supply ignores the command, you see an
  error and the panel keeps trying.
- Takes [SCPI commands](docs/scpi.md) over the network, for Python scripts and lab software.
- Works on your Wi-Fi, or on the board's own network when there is none.
- Updates itself over Wi-Fi, from Settings.
- Has three themes: Dark, Black and Light. Black, in the screenshot, has the colours of the supply's screen.

## Logging

Under **Chart**, press **Start log**, give the log a name if you like, choose how often to log and press **Start**. You can close the page; the board carries on by itself.

| A row every | Room for about |
|---|---|
| 1 s | 17 hours |
| 10 s | 7 days |
| 1 min | 44 days |

Any interval from 1 second to 1 hour works. Each row is the reading at that time. The board reads the supply about twice a second
all the while, so the chart also shows the lowest and highest in between, and charge and energy count every reading.

- Choose a log in the list next to **Chart** to see it, also while it is running. **Save CSV** then saves the whole log.
- Press **Cursors** to see the charge and energy of the log, or drag A and B to measure a part of it.
- The log notes when the output went on or off and why, trips, changed settings and lost readings. **Add mark** puts a numbered mark of your own.
- It ends when you stop it, when its space is full, before an update and, if you leave that ticked, when the output turns off.
- To log a sequence from its start to its end, tick **Log it** in the **Sequence** tab.
- New logs use free space first and then replace the oldest ones.
- The CSV file has one reading per line: time, voltage, current, power, charge, energy and mode (CV, CC or OFF). When the mode
  changes between two rows, that moment gets a line of its own.
- After a power cut the log is still there, up to a minute before the cut. Logging stays off until you start it again.
- **Delete log** removes the log on the chart, and **Delete all logs** is in Settings under **Advanced**. You never have to: new logs find
  room by themselves. Deleting does not wear out the flash memory.
- The board writes readings to its flash memory only while a log is running. Flash wears out, but slowly: logging every second
  around the clock should take many years to reach its limit.

### Sending logs to MQTT

If you have an MQTT broker, such as the one Home Assistant uses, the board can send it every log while it runs. Enter the
broker's IP address or name (`.local` names work too) under **Settings**; leave it empty and nothing is sent. After **Save** the
page tells you whether the broker accepts the login. The board only sends. Nothing on MQTT can change a
setting or switch the output.

- Each row goes to `riden/log`, at the interval of the log. `mode` is `CV`, `CC`, `off`, `none` (the supply didn't answer) or `keypad`:

  ```json
  {"log":12,"row":340,"time":1798658580,"mode":"CC","v":12.01,"vmin":11.98,"vmax":12.02,"i":1.503,"imin":1.490,"imax":1.510,"iavg":1.501,"pavg":18.03}
  ```

- Each event goes to `riden/event`: output on or off and why, trips, changed settings, marks and the end of the log:

  ```json
  {"log":12,"time":1798658583,"event":"off","why":"charge","vset":12.00,"iset":2.000,"v":12.01,"i":1.503}
  ```

- `riden` is the topic from Settings. Choose another one for each board if you have several.
- Rows are sent once. What the broker misses, such as the first rows while the board connects, is still in the log on the board, and
  `row` shows the gap.
- Readings and the password cross your network unencrypted. Give the board its own broker account that may only publish to its topic.

## Finding out what happened

**Settings**, **Events** lists what happened lately and who did it: output on or off, tripped protections, changed settings, wrong commands, lost
connections, failed requests to the supply and restarts of the board. Commands show the IP address they came from.

- The board keeps the last 30 to 60 events, also with the page closed, and forgets them when it restarts. A page that stays open keeps
  up to 1000, also over a restart.
- CC and CV are not in the list. The chart and the logs show them.
- **Save as file** helps when you report a problem. Look through the file first: it has the addresses and commands from your network.

## What you need

- A **Riden RK6006**, the only model I have and the only one tested. See [Other models](#other-models) for the rest.
- A Wi-Fi board small enough to fit inside the supply, which powers it:
  - an **ESP8266 with 4 MB of flash**, such as a NodeMCU. This is the one I use. I haven't tried Riden's own Wi-Fi module.
  - or an **ESP32-C3 with 4 MB of flash**, such as the SuperMini. **It has never run on a real one yet**, see [ESP32-C3](#esp32-c3).
- Four wires, and a soldering iron if your board or connector needs one.
- For the installation, a computer with Chrome or Edge and a USB cable.

### Other models

The firmware also knows the **RD6006, RD6006P, RD6012, RD6018, RD6018P, RD6024 and RD6030**. **Nobody has tried it with any of them yet.** Their
limits and registers come from what other projects found out, and the page says that a model is not tested. If you have one:

- Set the supply to 115200 baud and address 1. I don't know the pins of its connector, so look them up for your model before you connect anything.
- Start with nothing on the output. Compare voltage and current on the page with the supply's own display and a multimeter.
- Then tell me how it went, [in an issue](https://github.com/Fyfar/riden-panel/issues), also if everything works.

RD6012, RD6018, RD6024 and RD6030 set and show the current in steps of 10 mA. Any other supply, such as the RD6012P or the RD6012H, can only be
switched off: the page shows its model number, and the board refuses everything else. DPS and DPH supplies speak another language and don't work.

### ESP32-C3

The same panel, with the same page and commands. I have no such board, so I could only run the firmware in an emulator, which has no Wi-Fi. If you try one:

- **Test it on the desk first.** Install it over USB, connect it to your Wi-Fi and use the page for a while. It will say that the supply isn't answering.
  Install an update over Wi-Fi as well, and switch your router off and on. Inside the supply you can't reach its USB any more.
- It starts with the lowest transmit power, because some of these boards can't connect with more. If the signal is weak, choose more in Settings,
  under **Advanced**. After 3 minutes without your Wi-Fi it tries full power and your choice in turn.
- Then tell me how it went, [in an issue](https://github.com/Fyfar/riden-panel/issues), also if everything works.

Other ESP32 chips, such as the ESP32-S3, don't work with it.

## Install

You need USB only this once. Later updates go over Wi-Fi, so the supply can stay closed.

**1. Put the firmware on the board.** Do this before the board goes into the supply. Connect it to the computer over USB,
open the **[installer](https://fyfar.github.io/riden-panel/)** in Chrome or Edge and press **Install**.

**2. Install the board inside the supply.** Unplug USB. Disconnect the supply from its input power and from everything on
its output, then open it. Wire the board to the Bluetooth connector:

| Supply | ESP8266 | ESP32-C3 |
|---|---|---|
| Rx | D4 | 4 |
| Tx | D7 | 3 |
| GND | GND | GND |
| 5V | 5V | 5V |

Make sure the board can't touch any metal or other electronics inside.

> [!WARNING]
> Never connect USB and the supply's 5V at the same time.

**3. Switch the supply on** and set **Interface** to **Bluetooth** in its own menu.

**4. Connect the board to your Wi-Fi.** With your phone, join the network called `Riden-Panel-` and four characters. The
password is `ridenpanel`. A page opens where you choose your Wi-Fi. If it doesn't open, go to `http://192.168.4.1/setup`.

**5. Open [http://riden.local](http://riden.local)** on your own Wi-Fi. If your device can't find that name, use the
address the setup page showed you.

**6. Choose your own password** for the board's network in Settings. The first one is public.

## Use it

- **Set the voltage and current limit**, or pick a memory from M1 to M9. Changes apply at once, also while the output is on.
  Only a memory, a drag of the operating point and a typed value above the maximum, which becomes the maximum, wait for
  **Apply** then. Settings can make every change wait.
- **Press the big button** to switch the output on or off. It shows a spinner until the supply has answered.
- **Auto-off** switches the output off after a time, a charge or when the current drops. It works with
  the page closed.
- **Sequence** runs your steps one after another. Press **Run at next turn-on**, then the output button. **Off** in a step
  switches the output off for that time. The next step switches it back on by itself. **Ramp** goes from the step
  before to its own voltage and limit within its time, in small changes about a second apart. As the first step and after **Off** it starts
  from 0 V. **Stop at current limit** ends the sequence and
  switches the output off when the supply limits the current (CC). Each step gets 1.5 seconds to settle first.
  In a ramp, CC has to last 1.5 seconds. See [Good to know](#good-to-know) for what CC means here.
  - **At the end** the output turns off, unless you choose **Repeat** or **Keep output on**. That one counts for a single run. Without auto-off, only
    the supply's own cutoffs protect an output that stays on once the page is closed.
  - **Log it** records a log that starts and ends with the sequence, also if you close the page before. The button next to it sets the name and how
    often to log.
  - **Edit** opens the steps in place of the chart. Changes are kept on the board at once and start nothing.
  - **Export** saves the steps as a CSV file and **Import** reads one, also from a spreadsheet. Your steps stay as they are until you press
    **Accept**. A file looks like this:

    ```csv
    type,volts,amps,seconds
    hold,5,1,10
    ramp,12,1,60
    off,,,5
    hold,12,0.5,60
    ```
- **Disconnect** gives you the supply's own buttons back, after about 5 seconds. They are locked while the board talks to the
  supply. **Connect**, or opening the page again, takes over.

If the page says that the supply is not answering, compare the address in the supply's menu with **Modbus address** in Settings, under **Advanced**.
Turn the output off before you change it in the supply's menu: until both match, the board can't switch the output off.

### When the supply's own buttons work

With no page open, the supply works like one without the panel:

- **After power-up** the board takes one look at the supply and then leaves it alone.
- **Opening the page** connects, and so does a script. Nothing changes on the supply, and an output that is on stays on.
- **About half a minute after you close the page**, or lock your phone, the buttons work again. The output stays as it is, and
  the board no longer watches it.
- **A log, a sequence or auto-off with the output on** carries on without the page. The buttons are free half a minute after it
  has ended.

Auto-off can't act on an output that you turn on at the supply while the board is disconnected. If you want the board to watch all the
time, tick **Stay connected when the page is closed** in Settings. The supply's buttons then stay locked.

### Without Wi-Fi

If you skip step 4, the board's own network stays on, and the whole panel works at `http://192.168.4.1`. Turn mobile data
off if the page doesn't load.

If your Wi-Fi disappears for 3 minutes, the board opens that network for 10 minutes at a time until your Wi-Fi is back. You
can use the panel there or choose another Wi-Fi. The old one stays saved until a new one works.

### Updates

Turn the output off and press **Check for updates** in Settings, under **Updates**. The panel only asks GitHub when you press it.

**Don't switch the supply off during an update.** The supply powers the board, and if it loses power while it puts the new version in
place, it may not start again. Then you have to open the case and install the firmware over USB. Wait until the page is back, about half
a minute.

Without internet, download the `.bin` file from [Releases](https://github.com/Fyfar/riden-panel/releases) on another device
and choose it with **Update from a file**. This updates the board only, never the supply.

## Safety

The output goes on when you ask for it: with the button on the page, on the supply itself, or with an explicit command
from your script. A sequence waits for that button too, but once it runs, it switches the output off and on as you
programmed it. Pressing the button stops it. If the board restarts, loses contact with the supply, or the
supply doesn't take a setting, the panel switches the output off and tells you why.

It can't do that while the board itself is down or disconnected from the supply, so always set the supply's own voltage and current cutoffs.

The panel has no login. Use it on a home network you trust, and don't open it to the internet.

Anyone nearby can read the password `ridenpanel` here and control your supply while the board's own network is open.
**Choose your own password in Settings, under Wi-Fi.**

## Good to know

- The supply also reports CC while nothing limits the current, for example while its voltage rises or at 0 V. The panel
  shows CC only when the current is at the limit too. What that can't do:
  - At a limit of 5 mA or less the supply can read 0 A, so the panel takes its CC as it is. It can be false, and
    **Stop at current limit** then ends a sequence for nothing.
  - At limits up to about 15 mA, a short false CC can still show while the voltage rises.
  - Checked with resistive loads up to 1 A. Higher limits and capacitive loads are not checked.
- The panel shows about two readings a second, because the supply's connection is slow.
- Settings has the board's Wi-Fi transmit power, under **Advanced**. If too little cuts it off, it tries full power after 3 minutes.
- SCPI over the network is off until you allow it in Settings, under **Advanced**.

## Support

Riden Panel is free and will stay free. I build it in my spare time, on my own supply. If it
saved you some time at the bench, or you just want to say thanks, you can chip in. It's entirely
optional and unlocks nothing.

Ko-fi doesn't work in my country, so these are the options that do:

| Method | How |
|---|---|
| PayPal | Send to `github@fyfar.uk` |
| Card, Apple Pay, Google Pay | [Monobank jar](https://send.monobank.ua/jar/3AkjJ2Sdzm). Any Visa or Mastercard from any bank works. The jar is in Ukrainian hryvnia and your bank converts it: 200 UAH is about $5, 400 UAH about $10, 600 UAH about $15 |
| USDT | `TJRxeLnhz9HVtbNYGnABvd7nodz2A7381f` on the TRON network (TRC-20 only; other networks will lose the funds) |

If none of these work for you, that's fine. Money isn't the only way to help:

- Tell me what broke. A bug report with your supply's model and firmware version is worth more than a coffee.
- Help me test [another model](#other-models). My bench only has an RK6006.
- Tell other owners of these supplies that it exists.
- Send a small pull request: a typo, a doc fix, anything.

Thanks for using it either way.

## For developers

You don't need any of this to use the panel. The page runs with a simulated supply, so you can try it without hardware:

```sh
cd web && npm ci && npm run dev
```

[CONTRIBUTING.md](CONTRIBUTING.md) explains the code, the tests and how to build the firmware yourself. Bug reports and pull
requests are welcome. For anything else, write to github@fyfar.uk.

> Independent project, not affiliated with or endorsed by Riden. Product names are used only to identify the hardware.

## License

[MIT](./LICENSE). The Barlow font in `web/fonts` has its own [license](web/fonts/OFL.txt).
