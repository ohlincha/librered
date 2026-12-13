# LibreRED

Open replacement for the PCCell "PC Frontend" of the R.E.D bench (Dell 7550 laptop, Kasia's group). C++17/Qt6.
- Hardware (photos + survey: beryllium ~/work/instruments/red/, private): BED2 system s/n 105, RED box (power sink
  dial, polarisation monitor), Compact Measurement Boxes s/n 078 (Box I, BED1-950-123) and 112, each an MCC
  USB-1208FS-Plus (s/n 02068B66, 02006BF3; which is which unknown); 2x JUMO CTI-500 (Modbus RTU, 19200);
  power supply over serial (SCPI strings in the vendor app; model unknown); everything via one Roline USB hub.
- Vendor program is .NET; never commit or publish its code or decompiled excerpts; facts in our own words go in
  protocols/pccell-red.md.
- Channel mapping in StationConfig::defaults() is a placeholder until the decompile notes arrive.
- Build/test on beryllium (~/src/librered, ~/build/librered) per the machine schedule.
