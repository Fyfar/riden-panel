# Riden Panel

**Control your Riden RK6006 bench power supply from a browser.** A small ESP8266 board connects to the supply's
Bluetooth connector and serves the panel over your Wi-Fi. Open it on a computer, tablet or phone. You don't need an
app, a cloud account or an internet connection.

[![Checks](https://img.shields.io/github/actions/workflow/status/Fyfar/riden-panel/checks.yml?branch=main&label=checks)](https://github.com/Fyfar/riden-panel/actions/workflows/checks.yml)
[![Release](https://img.shields.io/github/v/release/Fyfar/riden-panel?include_prereleases&label=release)](https://github.com/Fyfar/riden-panel/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-22c55e)](./LICENSE)
![Tested on: RK6006](https://img.shields.io/badge/tested%20on-RK6006-f59e0b)
![Stack: ESP8266 · C++ · Preact · TypeScript](https://img.shields.io/badge/stack-ESP8266%20·%20C%2B%2B%20·%20Preact%20·%20TypeScript-3b82f6)

![Riden Panel in a browser: output button, voltage and current settings, presets and an operating point map on the left, large live readings and a trend chart on the right](./images/panel.png)

> [!NOTE]
> This is an early version, tested on one RK6006 and not yet with a real load. Please set the supply's own voltage and
> current cutoffs.

## What it does

- Shows voltage, current and power in large digits, with charge, energy and a chart of the last 30 minutes.
- Sets voltage, current limit and both cutoffs. Type a value, step a digit, or drag the point on the map.
- Loads and saves the supply's own memories, M1 to M9.
- Switches the output off by itself after a set time or charge, or when the current drops.
- Runs sequences of up to 10 voltage and current steps. These and auto-off run on the board, so you can close the page.
- Takes [SCPI commands](docs/scpi.md) over the network, for Python scripts and lab software.
- Has three themes. The one in the screenshot copies the supply's screen.

## What you need

- A **Riden RK6006**. It is the only model I have, so it is the only one supported today. I'd like to support the rest
  of the RK and RD family. If you own one and can help test, [open an issue](https://github.com/Fyfar/riden-panel/issues).
- An **ESP8266 board with 4 MB of flash**, such as a NodeMCU. The supply powers it.
- Four wires.

## Get started

**1. Put the firmware on the board.** Connect the board to a computer over USB and open the
[installer](https://fyfar.github.io/riden-panel/) in Chrome or Edge. You can also
[build it yourself](CONTRIBUTING.md#building-the-firmware).

**2. Unplug USB and wire the board to the supply's Bluetooth connector.**

| Supply | ESP8266 |
|---|---|
| Rx | D4 |
| Tx | D7 |
| GND | GND |
| 5V | 5V |

> [!WARNING]
> Never connect USB and the supply's 5V at the same time.

**3. On the supply, set Interface to Bluetooth.**

**4. Connect it to your Wi-Fi.** With your phone, join the network `Riden-Panel-` and four characters. The password is
`ridenpanel`. A page opens where you choose your Wi-Fi. If it doesn't open, go to `http://192.168.4.1/setup`.

You can also skip this and use the panel right there, at `http://192.168.4.1`. Turn mobile data off if the page doesn't
load.

**5. Open [http://riden.local](http://riden.local)** on your own Wi-Fi. If your device can't find that name, use the
address the setup page showed you.

## Updates

Press **Check for updates** in Settings. The panel only asks GitHub when you press it. Without internet, download the
`.bin` file from [Releases](https://github.com/Fyfar/riden-panel/releases) on another device and choose it with **Update
from a file**. The output has to be off.

## Safety

The output goes on when you ask for it: with the button on the page, on the supply itself, or with an explicit command
from your script. A sequence waits for that button too. If the board restarts, loses contact with the supply, or the
supply doesn't take a setting, the panel switches the output off and tells you why.

It can't do that while the board itself is down, so always set the supply's own voltage and current cutoffs.

The panel has no login. Use it on a home network you trust, and don't open it to the internet.

Anyone nearby can read the password `ridenpanel` here and control your supply while the board's own network is open.
**Choose your own password in Settings.**

## Good to know

- The supply locks its own keypad while the panel talks to it. **Unlock keypad** pauses the panel, and the buttons work
  again after about 5 seconds.
- The panel shows about two readings a second, because the supply's connection is slow.
- If the board can't reach your Wi-Fi for 3 minutes, it opens its own network for 10 minutes, and repeats that until it
  has a connection. The panel works there too. Your Wi-Fi stays saved until a new one works.
- Settings has the board's Wi-Fi transmit power. If too little cuts it off, it goes back to full power after 3 minutes.
- SCPI over the network is off until you allow it in Settings.

## Try it without hardware

The page can run with a simulated supply:

```sh
cd web && npm ci && npm run dev
```

## Contributing

Bug reports and pull requests are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) explains the code and the tests.
For anything else, write to github@fyfar.uk.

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
- Help me test another RK or RD model. My bench only has an RK6006.
- Tell other owners of these supplies that it exists.
- Send a small pull request: a typo, a doc fix, anything.

Thanks for using it either way.

> Independent project, not affiliated with or endorsed by Riden. Product names are used only to identify the hardware.

## License

[MIT](./LICENSE). The Barlow font in `web/fonts` has its own [license](web/fonts/OFL.txt).
