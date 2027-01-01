"""Loads a sequence from a CSV file: python3 examples/sequence.py riden.local steps.csv [run]
The file looks like one from Export in the panel. With "run" it SWITCHES THE OUTPUT ON and waits until the sequence is over.
Needs nothing but Python. Allow SCPI in the panel's Settings first."""
import csv, sys, time
from sweep import Supply

def load(supply, rows):
    steps = []
    for row in rows:  # only known words and numbers go out: a cell could hold another command
        kind = row["type"].strip().upper()
        if kind not in ("HOLD", "RAMP", "OFF"):
            raise ValueError(f"{kind!r} is not hold, ramp or off")
        columns = ["seconds"] if kind == "OFF" else ["volts", "amps", "seconds"]
        steps.append(",".join([kind] + [f"{float(row[c]):.10g}" for c in columns]))
    supply.do("SEQ:CLE")
    for step in steps:
        supply.do("SEQ:ADD " + step)  # stops here if the step was refused
    count = int(supply.ask("SEQ:COUN?"))
    if count != len(rows):
        raise RuntimeError(f"{len(rows)} steps sent, but the panel has {count}")

if __name__ == "__main__":
    with open(sys.argv[2], newline="", encoding="utf-8-sig") as file:
        rows = list(csv.DictReader(file))
    supply = Supply(sys.argv[1])
    load(supply, rows)
    print(supply.ask("SEQ:STEP?").replace(";", "\n"))
    if sys.argv[3:] == ["run"]:
        try:
            supply.do("SEQ:RUN;:OUTP ON")
            while (step := supply.ask("SEQ:STAT?")) != "IDLE":
                print("step", step, supply.ask("MEAS:ALL?"))
                time.sleep(1)
            print("over:", supply.ask("OUTP:OFF:REAS?"))
        finally:
            supply.write("OUTP OFF")
            print("output:", supply.ask("OUTP?"))
