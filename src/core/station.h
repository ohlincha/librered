#pragma once
// The station: what is measured where (channels), the connections, and one reading of everything.
// A channel reads one quantity from an MCC box input, a Modbus register pair, or a power-supply query,
// and scales it: value = gain * raw + offset.
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVector>
#include <map>
#include <memory>

#include "core/mccdaq.h"
#include "core/modbus.h"
#include "core/psu.h"
#include "core/simulator.h"

struct Channel {
    enum class Source { Mcc, Modbus, Psu };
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
    // power supply
    QString query;
    double gain = 1, offset = 0;

    QJsonObject toJson() const;
    static Channel fromJson(const QJsonObject& o);
};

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
    double membraneAreaCm2 = 100;  // active area of one membrane, for power density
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
    // simulate: no hardware; the simulator answers every channel
    bool connect(const StationConfig& cfg, bool simulate, QString* err);
    void disconnect();
    bool isConnected() const { return connected_; }
    bool simulated() const { return simulate_; }
    // one reading of every channel at time t (s since the start); NaN where a channel failed, its error in errors
    QVector<double> read(double t, QStringList* errors);
    Simulator& simulator() { return sim_; }
    const StationConfig& config() const { return cfg_; }

private:
    StationConfig cfg_;
    bool connected_ = false, simulate_ = false;
    std::map<QString, std::unique_ptr<mcc::Board>> boards_;
    modbus::Master modbus_;
    Psu psu_;
    Simulator sim_;
};
