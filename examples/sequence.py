"""Loads a sequence from a CSV file: python3 examples/sequence.py riden.local steps.csv [run]
The file looks like one from Export in the panel. With "run" it SWITCHES THE OUTPUT ON and waits until the sequence is over.
Needs nothing but Python. Allow SCPI in the panel's Settings first."""
import csv, sys, time
from sweep import Supply

def load(supply, rows):
    supply.do("SEQ:CLE")
    for row in rows:
        kind = row["type"].upper()
        values = [kind, row["seconds"]] if kind == "OFF" else [kind, row["volts"], row["amps"], row["seconds"]]
        supply.do("SEQ:ADD " + ",".join(values))  # stops here if the step was refused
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
