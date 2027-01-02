# Riden Panel

**Control your Riden bench power supply from any browser.** Put a small, cheap Wi-Fi board inside an RK6006 or an RD60xx, and it
serves this page to your computer, tablet or phone. No app, no account, no cloud, and it works without internet.

[![Checks](https://img.shields.io/github/actions/workflow/status/Fyfar/riden-panel/checks.yml?branch=main&label=checks)](https://github.com/Fyfar/riden-panel/actions/workflows/checks.yml)
[![Release](https://img.shields.io/github/v/release/Fyfar/riden-panel?include_prereleases&label=release)](https://github.com/Fyfar/riden-panel/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-22c55e)](./LICENSE)
![Supplies: RK6006, RD6006, RD6012, RD6018, RD6024, RD6030](https://img.shields.io/badge/supplies-RK6006%20·%20RD6006%20·%20RD6012%20·%20RD6018%20·%20RD6024%20·%20RD6030-f59e0b)
![Boards: ESP8266, ESP32-C3, ESP32-S3](https://img.shields.io/badge/boards-ESP8266%20·%20ESP32--C3%20·%20ESP32--S3-3b82f6)

![Riden Panel in a browser: output button, voltage and current settings, presets and an operating point map on the left, large live readings and a trend chart with markers on the right, here with simulated values](./images/panel.png)

## Why you may want it

- **Read it from across the room.** Large voltage, current and power, and a chart of the last 30 minutes that you can zoom and measure.
- **Let it work alone.** Auto-off by time, charge or falling current. Sequences of up to 30 steps with ramps and pauses. Both run on the
  board, so you can close the page.
- **Keep the data.** Logs for hours or days on the board, saved as CSV or sent to your MQTT broker.
- **Set it quickly.** Type a value, step a digit, drag the operating point or pick one of the supply's memories.
- **Script it.** [SCPI commands](docs/scpi.md) over the network, for Python and lab software.
- **Trust what it shows.** It says the output is off only after the supply has confirmed it.

The supply keeps its own firmware, and its own buttons work again when you close the page. The [guide](docs/guide.md) explains everything in detail.

## Supported power supplies

| Model | Rated | Status |
|---|---|---|
| **RK6006** | 60 V, 6 A | Tested, this is the one I have |
| **RD6006**, **RD6006P** | 60 V, 6 A | Should work, not tested yet |
| **RD6012** | 60 V, 12 A | Should work, not tested yet |
| **RD6018**, **RD6018P** | 60 V, 18 A | Should work, not tested yet |
| **RD6024** | 60 V, 24 A | Should work, not tested yet |
| **RD6030** | 60 V, 30 A | Should work, not tested yet |

The panel recognises the model and uses its limits. Those of the RD models come from other open projects, so on the first start leave the output
empty and compare the page with the supply's display and a multimeter.

The RD6012P, the RD6012H and unknown models can only be switched off. DPS and DPH supplies speak another language and don't work.

> [!TIP]
> **Do you have any Riden supply? Your feedback is very welcome.** [Open an issue](https://github.com/Fyfar/riden-panel/issues) and tell me the model, the board
> and how it went, also if everything just works. That is how a model gets its "tested", and how a missing one gets added.

## Supported boards

| Board | Status |
|---|---|
| **ESP8266** with 4 MB of flash: NodeMCU, Wemos D1 mini | Tested with a NodeMCU |
| **ESP32-C3** with 4 MB of flash: C3 SuperMini and similar | Should work, tested only in an emulator |
| **ESP32-S3** with 4 MB of flash or more: S3 DevKitC-1, S3 SuperMini and similar | Should work, tested only in an emulator |

Other chips, such as the first ESP32 or the ESP32-C6, don't work with it, and neither do S3 boards with octal flash (WROOM-2).

With an ESP32-C3 or ESP32-S3, **try it on the desk first**, over USB: connect it to your Wi-Fi, open the page, install an update and switch your router off and on. Without a supply
the page says that it isn't answering. Once the board is inside, you can't reach its USB. It starts with low transmit power, because some
small boards can't connect with more. If the signal is weak, raise it in Settings, under **Advanced**.

## Install

You need the supply, a board, four wires, perhaps a soldering iron, and once a computer with Chrome or Edge and a USB cable. Later updates go over Wi-Fi.

### 1. Put the firmware on the board

Connect the board over USB, open the **[installer](https://fyfar.github.io/riden-panel/)** in Chrome or Edge and press **Install**.

### 2. Connect it to the supply

Unplug USB. Disconnect the supply from its input power and from everything on its output, then open it. The board takes the place of the
Bluetooth module (RK6006) or the Wi-Fi module (RD models):

| Pin of the module | ESP8266 | ESP32-C3, ESP32-S3 |
|---|---|---|
| Tx (the supply's Rx) | D4 | 4 |
| Rx (the supply's Tx) | D7 | 3 |
| GND | GND | GND |
| 5V | 5V | 5V |

Leave all other pins free. The signals are 3.3 V, so the board needs no level converter.

**RK6006**, the Bluetooth connector:

```text
          antenna side
     parts side   bottom side
  ENABLE   o  o   Rx
     GND   o  o   Tx
       -   o  o   GND
       -   o  o   -
      5V   o  o   -
```

**RD models**, the Wi-Fi connector, seen from the top of the module:

```text
         antenna side
     5V   o  o   GND
     Tx   o  o   EN
     Rx   o  o   3.3V
      -   o  o   -
```

Both drawings come from [these notes on the hardware](https://www.improwis.com/projects/hw_RD6024powersupply/#HardwaredetailsforRK6006) and name the pins as the original
module sees them. I haven't checked them pin by pin, and revisions may differ, so **find 5V and GND with a multimeter before you connect the board**. Make sure it can't touch any metal or
other electronics inside.

> [!WARNING]
> Never connect USB and the supply's 5V at the same time.

### 3. Set up the supply

Switch it on and open its own menu:

- **Interface:** **Bluetooth** on an RK6006, **TTL** on an RD model.
- **Baud rate** 115200 and **address** 1, if the menu has them.

### 4. Connect the board to your Wi-Fi

1. With your phone, join the network called `Riden-Panel-` and four characters. The password is `ridenpanel`.
2. Choose your Wi-Fi on the page that opens. If it doesn't open, go to `http://192.168.4.1/setup`.
3. Back on your own Wi-Fi, open **[http://riden.local](http://riden.local)**, or the address the setup page showed you.
4. Choose your own password for the board's network in Settings. The first one is public.

If the page says that the supply is not answering, check the settings from step 3 and that Tx and Rx aren't swapped.

## Safety

- **Always set the supply's own voltage and current cutoffs.** The panel can't switch anything off while the board is down or disconnected from the supply.
- The output goes on only when you ask for it: with the button on the page, on the supply, or with a command from your script. A sequence
  that you started switches it off and on as you programmed it.
- If the board restarts, loses contact with the supply or the supply doesn't take a setting, the panel switches the output off and tells you why.
- The panel has no login. Use it on a home network you trust, and don't open it to the internet.
- Anyone nearby can read the password `ridenpanel` here and control your supply while the board's own network is open. **Choose your own.**
- Don't switch the supply off during an update. If the board stops starting, you have to open the case. [More about updates](docs/guide.md#updates).

This is an early version, used with a real load only up to 1.5 A.

## Help the project

- **Tell me how it works with your supply**, or what broke, [in an issue](https://github.com/Fyfar/riden-panel/issues). The model and the firmware version help most.
- Tell other owners of these supplies that it exists.
- Send a pull request, even for a typo. [CONTRIBUTING.md](CONTRIBUTING.md) explains the code and the tests. The page runs with a simulated supply, so you can
  try it without hardware: `cd web && npm ci && npm run dev`.

Riden Panel is free and will stay free. If it saved you some time at the bench, you can chip in. It's optional and unlocks nothing:

| Method | How |
|---|---|
| PayPal | Send to `github@fyfar.uk` |
| Card, Apple Pay, Google Pay | [Monobank jar](https://send.monobank.ua/jar/3AkjJ2Sdzm). Any Visa or Mastercard from any bank works. The jar is in Ukrainian hryvnia and your bank converts it: 200 UAH is about $5, 400 UAH about $10, 600 UAH about $15 |
| USDT | `TJRxeLnhz9HVtbNYGnABvd7nodz2A7381f` on the TRON network (TRC-20 only; other networks will lose the funds) |

For anything else, write to github@fyfar.uk.

> Independent project, not affiliated with or endorsed by Riden. Product names are used only to identify the hardware.

## License

[MIT](./LICENSE). The Barlow font in `web/fonts` has its own [license](web/fonts/OFL.txt).
