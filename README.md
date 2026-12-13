# LibreRED

Open software for reverse electrodialysis (RED) and electrodialysis benches: the PCCell RED/BED systems with
their measurement boxes (MCC USB-1208FS-Plus inside), JUMO CTI-500 conductivity transmitters (Modbus RTU) and a
laboratory power supply. Windows, macOS and Linux.

![How the PCCell RED bench is connected](docs/setup.svg)

**Status: in development, not yet released, untested on the instrument.** The core (data acquisition, Modbus,
power supply, simulator, measurement file) builds and passes its tests; the program window comes next.

## Requirements

- Windows: the MCC data acquisition software (Universal Library, `cbw64.dll`).
- Linux, macOS: [uldaq](https://github.com/mccdaq/uldaq) (MCC's open-source library).
- Without either, LibreRED runs its simulator.

## Command line

```
LibreREDCLI devices                      # MCC boxes and serial ports found
LibreREDCLI simulate --seconds 600 --load 2 --out run.csv
```

C. André Ohlin, Umeå University. MIT licence.
