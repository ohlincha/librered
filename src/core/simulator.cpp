#include "core/simulator.h"

#include <cmath>
#include <limits>

double Simulator::ocv() const {
    const double R = 8.314462618, F = 96485.33212;
    const double T = tempC + 273.15;
    // ideal-solution Nernst potential across one membrane pair (cation + anion membrane)
    return cellPairs * 2 * permselectivity * R * T / F * std::log(cHigh / cLow);
}

double Simulator::jitter(double t, int seed) const {
    // deterministic, smooth-looking noise
    const double x = std::sin(t * 1.7 + seed * 12.9898) * 43758.5453;
    return (x - std::floor(x) - 0.5) * 2;  // -1..1
}

double Simulator::voltage(double t) const {
    const double e = ocv();
    const double u = std::isinf(rLoad) || rLoad > 1e9 ? e : e * rLoad / (rLoad + rStack);
    return u * (1 + noise * jitter(t, 1));
}

double Simulator::current(double t) const {
    if (rLoad > 1e9) return 0;
    return ocv() / (rLoad + rStack) * (1 + noise * jitter(t, 2));
}

double Simulator::conductivity(double c) {
    // NaCl, 25 °C: Kohlrausch-type fit, good to a few % up to 1 mol/L
    const double lambda0 = 126.4;  // S cm2/mol
    const double lambda = lambda0 - 89.0 * std::sqrt(c) + 40.0 * c;
    return lambda * c;  // mS/cm (S cm2/mol * mol/L / 1000 * 1000)
}

double Simulator::value(const QString& key, double t) const {
    if (key == QLatin1String("U")) return voltage(t) * 1000;  // mV
    if (key == QLatin1String("Rload")) return rLoad > 1e9 ? std::numeric_limits<double>::infinity() : rLoad;
    if (key == QLatin1String("Ref1")) return -300 + 2 * jitter(t, 7);
    if (key == QLatin1String("Ref2")) return 2 * jitter(t, 8);
    if (key == QLatin1String("I")) return current(t);
    if (key == QLatin1String("kappa_1")) return conductivity(cHigh) * (1 + noise * jitter(t, 3));
    if (key == QLatin1String("kappa_2")) return conductivity(cLow) * (1 + noise * jitter(t, 4));
    if (key == QLatin1String("T_1")) return tempC + 0.05 * jitter(t, 5);
    if (key == QLatin1String("T_2")) return tempC + 0.1 + 0.05 * jitter(t, 6);
    return std::numeric_limits<double>::quiet_NaN();
}
