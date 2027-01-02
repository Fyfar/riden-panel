# SCPI

Allow it first: Settings, "Allow SCPI control over the network". The choice is kept. Then connect to TCP port 5025 on
`riden.local` or the board's address (VISA: `TCPIP::riden.local::5025::SOCKET`). Lines end with `\n`. Two clients at a time.

```
$ nc riden.local 5025
*IDN?
Riden,RK6006,1234,0.6.0
APPL 5,0.5;OUTP ON
MEAS:ALL?
5.00,0.123,0.61
```

A Python example is in [examples/sweep.py](../examples/sweep.py).

A connected client or any command connects the board to the supply and locks the supply's keypad. Half a minute after the last use
the keypad is free again, unless a log, sequence or auto-off is at work. After `SYST:LOC`, or **Disconnect** on the page, only
`SYST:REM`, `OUTP OFF` or opening the page connects again.

## How a line is handled

- **All or nothing.** A line is checked completely first. If anything in it is wrong (an unknown command, a bad value, a value
  beyond a limit) nothing is carried out and nothing changes, a live output stays on. `VOLT 99;OUTP ON` only gives an error.
- **Errors** wait until you ask with `SYST:ERR?`. Each connection has its own list. `0,"No error"` means none are left.
- **Settings in one line go to the supply together**, in a safe order, and always before `OUTP ON`.
- **Every setting is read back.** If the supply doesn't take it, you get error -240 and the output is switched off.
- **An unknown model is only switched off.** If the supply is not one the panel supports, everything that sets or reads it gives error
  -221 with its model number. `OUTP OFF` works.
- **Auto-off goes on during a long line.** If it, or somebody's `OUTP OFF` over HTTP, switches the output off meanwhile, the rest of
  the line is skipped with error -221.
- `;` continues at the level of the command before it, as SCPI requires: `VOLT:PROT 6;LEV?`. Start with `:` to begin at the
  top: `VOLT:PROT 6;:CURR 1`. Commands without a level, such as `VOLT 5;CURR 1`, need no `:`.
- Capital letters are the short form: `VOLTage` accepts `VOLT` and `VOLTAGE`. Case doesn't matter. `[...]` can be left out.
- Values may have a unit (`500 mA`, `5 V`) or be `MIN` or `MAX`.
- The supply answers about 7 requests a second. A setting takes about half a second, a `MEAS` about 0.3 s.
- Closing the connection leaves the output as it is. Lines sent before are still carried out, so a script can send `OUTP OFF` and
  leave at once. An answer only arrives while the connection is open: don't close it, or your side of it, before you have read it.
- A web browser's request is dropped, so a website you visit can't send commands through your browser.

## Output and settings

| Command | |
|---|---|
| `[SOUR:]VOLTage <V>`, `VOLT?` | voltage |
| `[SOUR:]CURRent <A>`, `CURR?` | current limit. A supply that counts in 10 mA gets the nearest step |
| `APPLy <V>,<A>`, `APPL?` | both |
| `[SOUR:]VOLTage:PROTection <V>`, `?` | over-voltage cutoff |
| `[SOUR:]CURRent:PROTection <A>`, `?` | over-current cutoff |
| `VOLTage:PROTection:TRIPped?`, `CURRent:PROTection:TRIPped?` | 1 if that cutoff has switched the output off |
| `OUTPut ON\|OFF`, `OUTP?` | the output |
| `OUTPut:MODE?` | `CV`, `CC` or `OFF`. `CC` needs the current at the limit; at a limit of 5 mA or less (50 mA if the supply counts in 10 mA) it is the supply's own flag, which can be false |
| `OUTPut:OFF:REASon?` | `NONE`, `OVP`, `OCP`, `TIME`, `CHARGE`, `CURRENT`, `FINISHED`, `RESTART`, `LINK`, `UNCONFIRMED`, `UPDATE`, `CC` |
| `OUTPut:PON OFF`, `OUTP:PON?` | the supply's own "output on at power-up"; can only be switched off |

## Readings

`MEASure` asks the supply for a new reading, `FETCh` repeats the last one (up to 0.5 s old) at once.
After changing the voltage give the supply about a second before measuring.

| Command | |
|---|---|
| `MEASure:VOLTage?`, `CURRent?`, `POWer?` | V, A, W |
| `MEASure:ALL?` | all three from the same moment |
| `MEASure:INPut?`, `TEMPerature?` | input voltage, temperature in °C |
| `MEASure:CHARge?`, `ENERgy?` | Ah and Wh as counted by the supply |
| `FETCh:VOLTage?`, `CURRent?`, `POWer?`, `ALL?` | |

## Auto-off and sequence

They run on the board, so they keep working after your script ends. They never start with the output off: that takes `OUTP ON`.
A running sequence switches the output back on after an `OFF` step of its own. `OUTP OFF` in such a step ends the sequence, and so
does `OUTP ON`, which switches on at once. Auto-off by time goes on counting in an `OFF` step, the low current is not counted.
Changes work at once. To spare the board's flash they are saved at most once a minute, a few seconds after the last one, so a power cut can lose the last minute's.

| Command | |
|---|---|
| `OUTPut:AUTO:TIME <minutes>`, `OUTP:AUTO:TIME:STATe ON\|OFF` | off after a time |
| `OUTPut:AUTO:CHARge <Ah>`, `...:STATe` | off after a charge |
| `OUTPut:AUTO:CURRent <A>`, `...:STATe` | off when the current stays below this for 10 s |
| `SEQuence:CLEar` | removes all steps |
| `SEQuence:ADD HOLD,<V>,<A>,<s>` | adds a step at the end, 30 at most. Stored exactly as sent, or refused |
| `SEQuence:ADD RAMP,<V>,<A>,<s>` | goes from the step before to these values within the time, in changes about a second apart. As the first step, in each repeat and after an `OFF` step it starts from 0 V. So with the output already on, the voltage drops first |
| `SEQuence:ADD OFF,<s>` | keeps the output off for that time. Not as the first step |
| `SEQuence:COUNt?` | the number of steps |
| `SEQuence:STEP? [n]` | all steps, or step n, as `SEQ:ADD` takes them: `HOLD,5.00,1.000,10;RAMP,12.00,1.000,60;OFF,5`. One line can ask for 30 steps at most |
| `SEQuence:RUN [ONCE\|LOOP\|KEEP]` | with the output off it waits for `OUTP ON`. After the last step the output goes off (`ONCE`, also without a word), the sequence starts again (`LOOP`), or the output stays on with the last values (`KEEP`; after a last `OFF` step it stays off). With `KEEP` auto-off goes on working. Without it, only the supply's own cutoffs protect once the board has disconnected |
| `SEQuence:CCSTop ON\|OFF`, `?` | on: when the supply limits the current (CC) in a running sequence, the output goes off and the sequence ends. `CC` is what `OUTPut:MODE?` shows. In a ramp and in the first 1.5 s of a step it has to last 1.5 s. With a limit of 5 mA or less (50 mA if the supply counts in 10 mA), a false CC can end the sequence. Kept, also works during a run |
| `SEQuence:STOP` | stops, the output stays as it is |
| `SEQuence:STATe?` | `IDLE`, `WAIT` or the step number, also in an `OFF` step |

### Load a sequence

Load the steps, check that all of them arrived, then run:

```
SEQ:CLE
SEQ:ADD HOLD,5,1,10
SEQ:ADD RAMP,12,1,60
SEQ:ADD OFF,5
SEQ:COUN?          answers 3
SEQ:RUN
OUTP ON
```

Changing to the next step takes about a second, which is part of that step's time, so a long sequence ends on time. Steps of one or
two seconds may take longer than set.

A refused step is missing and the others stay, so `SEQ:COUN?` shows whether one is. Steps can't be changed while a sequence waits
or runs: send `SEQ:STOP` first. [`examples/sequence.py`](../examples/sequence.py) does all this with a CSV file from the page's **Export**.

## The rest

| Command | |
|---|---|
| `*SAV <1..9>` | store voltage, current and cutoffs in the supply's memory |
| `*RCL <1..9>` | load voltage and current; the cutoffs stay as they are |
| `*RST` | output off, sequence and auto-off off; the settings stay |
| `SYSTem:LOCal` | disconnect: go silent so that the supply unlocks its keypad (after about 5 s) |
| `SYSTem:REMote` | connect again |
| `SYSTem:KLOCk?` | 1 if the keypad is locked |
| `SYSTem:BEEPer:STATe`, `DISPlay:BRIGhtness <0..5>` | |
| `*IDN?` `*CLS` `*OPC` `*OPC?` `*WAI` `*TST?` `*ESE` `*ESR?` `*SRE` `*STB?` `SYST:ERR?` `SYST:ERR:COUNt?` `SYST:VERS?` | standard |
