# Guide

Everything about using the panel. New here? Start with the [README](../README.md).

- [Use it](#use-it)
- [When the supply's own buttons work](#when-the-supplys-own-buttons-work)
- [Without Wi-Fi](#without-wi-fi)
- [Updates](#updates)
- [Logging](#logging) and [MQTT](#sending-logs-to-mqtt)
- [Finding out what happened](#finding-out-what-happened)
- [Good to know](#good-to-know)
- [SCPI commands](scpi.md)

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

## When the supply's own buttons work

With no page open, the supply works like one without the panel:

- **After power-up** the board takes one look at the supply and then leaves it alone.
- **Opening the page** connects, and so does a script. Nothing changes on the supply, and an output that is on stays on.
- **About half a minute after you close the page**, or lock your phone, the buttons work again. The output stays as it is, and
  the board no longer watches it.
- **A log, a sequence or auto-off with the output on** carries on without the page. The buttons are free half a minute after it
  has ended.

Auto-off can't act on an output that you turn on at the supply while the board is disconnected. If you want the board to watch all the
time, tick **Stay connected when the page is closed** in Settings. The supply's buttons then stay locked.

## Without Wi-Fi

If you skip choosing your Wi-Fi during the installation, the board's own network stays on, and the whole panel works at `http://192.168.4.1`. Turn mobile data
off if the page doesn't load.

If your Wi-Fi disappears for 3 minutes, the board opens that network for 10 minutes at a time until your Wi-Fi is back. You
can use the panel there or choose another Wi-Fi. The old one stays saved until a new one works.

## Updates

Turn the output off and press **Check for updates** in Settings, under **Updates**. The panel only asks GitHub when you press it.

**Don't switch the supply off during an update.** The supply powers the board, and if it loses power while it puts the new version in
place, it may not start again. Then you have to open the case and install the firmware over USB. Wait until the page is back, about half
a minute.

Without internet, download the `.bin` file from [Releases](https://github.com/Fyfar/riden-panel/releases) on another device
and choose it with **Update from a file**. This updates the board only, never the supply.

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
