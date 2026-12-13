# PCCell RED/BED bench (system 105): connections

Facts established from the installed set-up and its configuration (December 2026); untested by LibreRED on the
instrument.

All devices reach the PC through one USB 2.0 hub.

| Device | Link | What it gives |
|---|---|---|
| MCC USB-1208FS-Plus s/n 02006BF3 (RED box) | USB | ch2: stack voltage, 1 V in = 1 V, differential, ±1…±10 V chosen per reading; ch0, ch1: reference electrodes 1, 2; ch3: position code of the load-resistor dial |
| MCC USB-1208FS-Plus s/n 02068B66 (measurement box) | USB | ch0, ch1: conductivity 1, 2 (mS/cm = V × 1.15 × range factor × calibration); ch2, ch3: temperature 1, 2 (°C = 10 × V); port B: range of conductivity 1 (bits 0-1) and 2 (bits 2-3) |
| JUMO CTI-500 ×2 | Modbus RTU, 19200 8N1, slaves 1 and 2, function 3 | float at 0x2002 conductivity (0x2004 temperature-compensated), 0x2102 temperature |
| Flow counter | Modbus RTU, slave 10 | registers 11-12 |
| Manson power supply (ED mode) | USB-serial (CP2102 or FT232R), 9600 8N1, CR | GETD (read voltage/current/mode), VOLTnnn, CURRnnn, SOUT, GMAX |

The vendor program finds boards by serial number at start only. When the RED box board is missing it writes fixed
values (Ref1 −300, Ref2 0, ΔU 3000, Rload 18000) without a warning. LibreRED leaves the channels of a missing box
empty, says so, and keeps trying to open it; another meter can stand in for the missing quantity.

## Details

- Reference electrodes: mV = 300 × V − 1500 (minus a per-electrode shift, 0 on system 105).
- Load dial (RED box ch3): measured on system 105 (2026-12-13), position → volts: 0 Ω 0.000, 2 Ω 9.56, 5 Ω 0.049,
  20 Ω 0.210, 80 Ω 0.784, ∞ 1.519 (±1 count, steady). LibreRED uses thresholds halfway between these. The vendor
  program's thresholds (5 Ω above 0.05 V, 20 Ω above 0.15 V, 80 Ω above 0.5 V, open above 1.1 V, 2 Ω above 5 V)
  put the 5 Ω position (0.049 V) just below its band, so it reads 5 Ω as open.
- pH 1/2: the vendor program expects them on a third MCC board (s/n 1FB01FB, ch0/ch1) with a two-point calibration
  (readings at pH 7 and pH 4). On system 105 that board is absent and the pH probe is not connected (2026-12-13).
- Conductivity ranges: 1000 / 200 / 20 / 2 mS/cm, code 0 / 1 / 2 / 3 (bits shifted by 2 for conductivity 2);
  range factors 100 / 20 / 2 / 0.2. Starts at 1000. The vendor program switches down below 95 % of the next
  range's full scale and up above 97.5 % of the current range, after at least four readings in a range, and logs
  readings taken while the transmitter settles; LibreRED waits and measures again instead.
- Calibration on system 105: conductivity 1 × 1, conductivity 2 × 2 (to be checked with a standard), temperatures × 1;
  membrane area 64 cm², 10 cell pairs.
- Manson power supply: GETD → VVVVIIIIS (V/100, A/100); VOLTnnn / CURRnnn set tenths (three digits).
- Flow counter (Modbus slave 10, function 3, registers 11-12, uint16 × factor): never read correctly by the vendor
  program on this system (fixed 10 and 20 written instead).
