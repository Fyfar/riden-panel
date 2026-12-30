"""Steps the voltage and prints a table: python3 examples/sweep.py rk6006.local
SWITCHES THE OUTPUT ON, 1 to 5 V with a 0.1 A limit. Needs nothing but Python. Allow SCPI in the panel's Settings first."""
import socket, sys, time

class Supply:
    def __init__(self, host, port=5025):
        self.file = socket.create_connection((host, port), 5).makefile("rw", newline="\n")

    def write(self, line):
        self.file.write(line + "\n")
        self.file.flush()

    def ask(self, line):
        self.write(line)
        return self.file.readline().strip()

    def do(self, line):  # carries it out and stops the script if it was refused
        self.write(line)
        error = self.ask("SYST:ERR?")
        if not error.startswith("0,"):
            raise RuntimeError(f"{line}: {error}")

if __name__ == "__main__":
    supply = Supply(sys.argv[1])
    print(supply.ask("*IDN?"))
    try:
        supply.do("APPL 1,0.1;OUTP ON")
        print("set V, V, A, W")
        for volts in (1, 2, 3, 4, 5):
            supply.do(f"VOLT {volts}")
            time.sleep(1)
            print(volts, supply.ask("MEAS:ALL?"), sep=", ")
    finally:
        supply.write("OUTP OFF")
        print("output:", supply.ask("OUTP?"))
