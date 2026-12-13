# LibreRED

Open replacement for the PCCell "PC Frontend" of the R.E.D bench (Dell 7550 laptop, Kasia's group). C++17/Qt6.
- Hardware (photos + survey: beryllium ~/work/instruments/red/, private): BED2 system s/n 105, RED box (power sink
  dial, polarisation monitor), Compact Measurement Boxes s/n 078 (Box I, BED1-950-123) and 112, each an MCC
  USB-1208FS-Plus (s/n 02068B66, 02006BF3); 2x JUMO CTI-500 (Modbus RTU, 19200);
  power supply over serial (Manson HCS, GETD protocol, 9600 CR); everything via one Roline USB hub.
- Vendor program is .NET; never commit or publish its code or decompiled excerpts; facts in our own words go in
  protocols/pccell-red.md.
- Channel map: protocols/pccell-red.md; 02006BF3 = RED box (U ch2, Ref ch0/1, dial code ch3), 02068B66 = cond/temp; still missing: 02068B66 scaling, dial code table, flow scaling, Manson GETD format, file format (asked the RED session).
- Build/test on beryllium (~/src/librered, ~/build/librered) per the machine schedule.
