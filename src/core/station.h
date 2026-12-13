#pragma once
// The station: what is measured where (channels), the connections, and one reading of everything.
// A channel reads one quantity from an MCC box input, a Modbus register pair, or a power-supply query,
// and scales it: value = gain * raw + offset.
#include <QElapsedTimer>
#include <QJsonObject>
#include <QStringList>
#include <QList>
#include <QString>
#include <QVector>
#include <map>
#include <memory>

#include "core/mccdaq.h"
#include "core/modbus.h"
#include "core/psu.h"
#include "core/simulator.h"
#include "core/victor.h"

struct Channel {
    enum class Source { Mcc, Modbus, Psu, Dmm };
    QString key;    // short, stable: "U", "I", "kappa_1", ...
    QString label;  // shown and written in the file header
    QString unit;
    Source source = Source::Mcc;
    // MCC
    QString box;  // serial number of the board
    int input = 0;
    bool differential = true;
    double rangeVolts = 10;  // 0: automatic (differential inputs)
    // Modbus
    int slave = 1;
    int function = 4;
    int address = 0;
    bool highWordFirst = true;
    // multimeter (VICTOR): the meter (empty: the first found) and the unit it must show; value = gain * SI value
    QString meter;
    QString meterUnit = QStringLiteral("V");
    // power supply: a query whose reply holds the number; "GETD" (Manson): field 0 voltage, 1 current
    QString query;
    int field = 0;
    double gain = 1, offset = 0;
    // how the reading becomes the value:
    //   linear        value = gain * raw + offset
    //   dial          MCC volts -> load resistance (ohm) by thresholds, last match wins; a negative ohm value
    //                 in the table = open (infinite), 0 = short circuit; below every threshold: unknown (NaN)
    //   conductivity  range-switched transmitter: value = raw * gain * rangeFactors[code] + offset; the range code
    //                 (0 = widest) is written to digital port B at bit rangeShift (2 bits)
    QString kind = QStringLiteral("linear");
    QList<QPair<double, double>> dial;  // (volts above, ohm)
    QList<double> rangeFactors;         // per range code 0..3
    int rangeShift = 0;

    QJsonObject toJson() const;
    static Channel fromJson(const QJsonObject& o);
};

// the load-resistance dial: MCC volts -> ohm (infinity when open, NaN when below every threshold)
double dialOhm(const Channel& c, double volts);

struct StationConfig {
    QList<Channel> channels;
    QString modbusPort;
    int modbusBaud = 19200;
    QString modbusParity = QStringLiteral("N");
    int modbusStopBits = 1;
    QString psuPort;
    int psuBaud = 9600;
    QString psuTerminator = QStringLiteral("\\n");  // escaped as written in the file
    double intervalS = 1.0;
    double membraneAreaCm2 = 64;  // active area of one membrane, for power density
    int cellPairs = 10;

    QJsonObject toJson() const;
    static StationConfig fromJson(const QJsonObject& o);
    static StationConfig defaults();
    bool save(const QString& path, QString* err) const;
    static bool load(const QString& path, StationConfig* cfg, QString* err);
    int indexOf(const QString& key) const;
};

class Station {
public:
    Station();
    ~Station();
    // simulate: no hardware; the simulator answers every channel. Always succeeds: what is missing is listed in
    // err (and by missing()), its channels read empty, and it is tried again every 10 s.
    bool connect(const StationConfig& cfg, bool simulate, QString* err);
    QStringList missing() const;
    // what is missing by name: box serial numbers, "modbus", "psu", "dmm"
    QStringList missingNames() const;
    void disconnect();
    bool isConnected() const { return connected_; }
    bool simulated() const { return simulate_; }
    // one reading of every channel at time t (s since the start); NaN where a channel failed, its error in errors
    QVector<double> read(double t, QStringList* errors);
    // quantities computed from the channels: names, units, and their values for one reading
    QStringList derivedKeys() const;
    QStringList derivedUnits() const;
    QVector<double> derive(const QVector<double>& values) const;
    Simulator& simulator() { return sim_; }
    const StationConfig& config() const { return cfg_; }

private:
    StationConfig cfg_;
    bool connected_ = false, simulate_ = false;
    std::map<QString, std::unique_ptr<mcc::Board>> boards_;
    modbus::Master modbus_;
    Psu psu_;
    victor::Meter meter_;
    Simulator sim_;
    std::map<QString, QElapsedTimer> retry_;  // box serial, "modbus", "psu", "dmm"
    std::map<QString, QString> problems_;
    void reopen(bool now);
    quint8 portB_ = 0;
    int settleMs = 2000;
    std::map<int, int> rangeCode_;  // channel index -> range code
    bool readConductivity(int index, mcc::Board& b, double* raw, QString* e);
};
