# PCCell RED/BED bench (system 105): connections

Facts established from the installed set-up and its configuration (December 2026); untested by LibreRED on the
instrument.

All devices reach the PC through one USB 2.0 hub.

| Device | Link | What it gives |
|---|---|---|
| MCC USB-1208FS-Plus s/n 02006BF3 (RED box) | USB | ch2: stack voltage, 1 V in = 1 V, differential, ±1…±10 V chosen per reading; ch0, ch1: reference electrodes 1, 2; ch3: position code of the load-resistor dial |
| MCC USB-1208FS-Plus s/n 02068B66 (measurement box) | USB | conductivity and temperature (analogue) |
| JUMO CTI-500 ×2 | Modbus RTU, 19200 8N1, slaves 1 and 2, function 3 | float at 0x2002 conductivity (0x2004 temperature-compensated), 0x2102 temperature |
| Flow counter | Modbus RTU, slave 10 | registers 11-12 |
| Manson power supply (ED mode) | USB-serial (CP2102 or FT232R), 9600 8N1, CR | GETD (read voltage/current/mode), VOLTnnn, CURRnnn, SOUT, GMAX |

The vendor program finds boards by serial number at start only. When the RED box board is missing it writes fixed
values (Ref1 −300, Ref2 0, ΔU 3000, Rload 18000) without a warning. LibreRED refuses to start a run when a
configured board is missing.
