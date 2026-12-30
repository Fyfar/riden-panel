# SCPI

Allow it first: Settings, "Allow SCPI control over the network". The choice is kept. Then connect to TCP port 5025 on
`riden.local` or the board's address (VISA: `TCPIP::riden.local::5025::SOCKET`). Lines end with `\n`. Two clients at a time.

```
$ nc riden.local 5025
*IDN?
Riden,RK6006,1234,0.1.0
APPL 5,0.5;OUTP ON
MEAS:ALL?
5.00,0.123,0.61
```

A Python example is in [examples/sweep.py](../examples/sweep.py).

## How a line is handled

- **All or nothing.** A line is checked completely first. If anything in it is wrong (an unknown command, a bad value, a value
  beyond a limit) nothing is carried out and nothing changes, a live output stays on. `VOLT 99;OUTP ON` only gives an error.
- **Errors** wait until you ask with `SYST:ERR?`. Each connection has its own list. `0,"No error"` means none are left.
- **Settings in one line go to the supply together**, in a safe order, and always before `OUTP ON`.
- **Every setting is read back.** If the supply doesn't take it, you get error -240 and the output is switched off.
- `;` continues at the level of the command before it, as SCPI requires: `VOLT:PROT 6;LEV?`. Start with `:` to begin at the
  top: `VOLT:PROT 6;:CURR 1`. Commands without a level, such as `VOLT 5;CURR 1`, need no `:`.
- Capital letters are the short form: `VOLTage` accepts `VOLT` and `VOLTAGE`. Case doesn't matter. `[...]` can be left out.
- Values may have a unit (`500 mA`, `5 V`) or be `MIN` or `MAX`.
- The supply answers about 7 requests a second. A setting takes about half a second, a `MEAS` about 0.3 s.
- Closing the connection leaves the output as it is.
- A web browser's request is dropped, so a website you visit can't send commands through your browser.

## Output and settings

| Command | |
|---|---|
| `[SOUR:]VOLTage <V>`, `VOLT?` | voltage |
| `[SOUR:]CURRent <A>`, `CURR?` | current limit |
| `APPLy <V>,<A>`, `APPL?` | both |
| `[SOUR:]VOLTage:PROTection <V>`, `?` | over-voltage cutoff |
| `[SOUR:]CURRent:PROTection <A>`, `?` | over-current cutoff |
| `VOLTage:PROTection:TRIPped?`, `CURRent:PROTection:TRIPped?` | 1 if that cutoff has switched the output off |
| `OUTPut ON\|OFF`, `OUTP?` | the output |
| `OUTPut:MODE?` | `CV`, `CC` or `OFF` |
| `OUTPut:OFF:REASon?` | `NONE`, `OVP`, `OCP`, `TIME`, `CHARGE`, `CURRENT`, `FINISHED`, `RESTART`, `LINK`, `UNCONFIRMED`, `UPDATE` |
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

They run on the board, so they keep working after your script ends. They never switch the output on.
Changes work at once. To spare the board's flash they are saved at most once a minute, so a power cut can lose the last minute's.

| Command | |
|---|---|
| `OUTPut:AUTO:TIME <minutes>`, `OUTP:AUTO:TIME:STATe ON\|OFF` | off after a time |
| `OUTPut:AUTO:CHARge <Ah>`, `...:STATe` | off after a charge |
| `OUTPut:AUTO:CURRent <A>`, `...:STATe` | off when the current stays below this for 10 s |
| `SEQuence:LIST <V>,<A>,<s>[,<V>,<A>,<s>...]`, `?` | up to 10 steps |
| `SEQuence:RUN [ONCE\|LOOP]` | with the output off it waits for `OUTP ON` |
| `SEQuence:STOP` | stops, the output stays as it is |
| `SEQuence:STATe?` | `IDLE`, `WAIT` or the step number |

## The rest

| Command | |
|---|---|
| `*SAV <1..9>` | store voltage, current and cutoffs in the supply's memory |
| `*RCL <1..9>` | load voltage and current; the cutoffs stay as they are |
| `*RST` | output off, sequence and auto-off off; the settings stay |
| `SYSTem:LOCal` | go silent so that the supply unlocks its keypad (after about 5 s) |
| `SYSTem:REMote` | take over again |
| `SYSTem:KLOCk?` | 1 if the keypad is locked |
| `SYSTem:BEEPer:STATe`, `DISPlay:BRIGhtness <0..5>` | |
| `*IDN?` `*CLS` `*OPC` `*OPC?` `*WAI` `*TST?` `*ESE` `*ESR?` `*SRE` `*STB?` `SYST:ERR?` `SYST:ERR:COUNt?` `SYST:VERS?` | standard |
