#pragma once
// A simulated reverse electrodialysis stack, so the program can be used and tested without the instrument.
// Open-circuit voltage from the concentration ratio (Nernst, per cell pair, with a permselectivity),
// a stack resistance, and the external load set on the power sink.
#include <QString>

class Simulator {
public:
    int cellPairs = 10;
    double permselectivity = 0.9;
    double cHigh = 0.5;    // mol/L, concentrated feed
    double cLow = 0.017;   // mol/L, dilute feed
    double tempC = 22;
    double rStack = 1.5;   // ohm, stack resistance
    double rLoad = 1e12;   // ohm, external load (infinite: open circuit)
    double noise = 0.002;  // relative

    double ocv() const;                // V
    double voltage(double t) const;    // V at the terminals
    double current(double t) const;    // A through the load
    // conductivity of NaCl solution (mS/cm) at concentration c (mol/L), 25 °C-referenced
    static double conductivity(double c);
    // simulated value of a channel by its key at time t (s); NaN for an unknown key
    double value(const QString& key, double t) const;

private:
    double jitter(double t, int seed) const;
};
