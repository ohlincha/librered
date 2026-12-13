#include "core/station.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <cmath>
#include <limits>

static QString sourceName(Channel::Source s) {
    switch (s) {
    case Channel::Source::Mcc: return QStringLiteral("mcc");
    case Channel::Source::Modbus: return QStringLiteral("modbus");
    case Channel::Source::Psu: return QStringLiteral("psu");
    }
    return {};
}

QJsonObject Channel::toJson() const {
    QJsonObject o{{"key", key}, {"label", label}, {"unit", unit}, {"source", sourceName(source)},
                  {"gain", gain}, {"offset", offset}};
    switch (source) {
    case Source::Mcc:
        o.insert("box", box);
        o.insert("input", input);
        o.insert("differential", differential);
        o.insert("range_v", rangeVolts);
        break;
    case Source::Modbus:
        o.insert("slave", slave);
        o.insert("function", function);
        o.insert("address", address);
        o.insert("high_word_first", highWordFirst);
        break;
    case Source::Psu:
        o.insert("query", query);
        break;
    }
    return o;
}

Channel Channel::fromJson(const QJsonObject& o) {
    Channel c;
    c.key = o.value("key").toString();
    c.label = o.value("label").toString(c.key);
    c.unit = o.value("unit").toString();
    const QString s = o.value("source").toString();
    c.source = s == QLatin1String("modbus") ? Source::Modbus : s == QLatin1String("psu") ? Source::Psu : Source::Mcc;
    c.box = o.value("box").toString();
    c.input = o.value("input").toInt();
    c.differential = o.value("differential").toBool(true);
    c.rangeVolts = o.value("range_v").toDouble(10);
    c.slave = o.value("slave").toInt(1);
    c.function = o.value("function").toInt(4);
    c.address = o.value("address").toInt();
    c.highWordFirst = o.value("high_word_first").toBool(true);
    c.query = o.value("query").toString();
    c.gain = o.value("gain").toDouble(1);
    c.offset = o.value("offset").toDouble(0);
    return c;
}

QJsonObject StationConfig::toJson() const {
    QJsonArray ch;
    for (const Channel& c : channels) ch.append(c.toJson());
    return QJsonObject{{"format", "librered-station-1"},
                       {"channels", ch},
                       {"modbus", QJsonObject{{"port", modbusPort}, {"baud", modbusBaud}, {"parity", modbusParity},
                                              {"stop_bits", modbusStopBits}}},
                       {"psu", QJsonObject{{"port", psuPort}, {"baud", psuBaud}, {"terminator", psuTerminator}}},
                       {"interval_s", intervalS},
                       {"membrane_area_cm2", membraneAreaCm2},
                       {"cell_pairs", cellPairs}};
}

StationConfig StationConfig::fromJson(const QJsonObject& o) {
    StationConfig c;
    for (const auto& v : o.value("channels").toArray()) c.channels.append(Channel::fromJson(v.toObject()));
    const QJsonObject m = o.value("modbus").toObject();
    c.modbusPort = m.value("port").toString();
    c.modbusBaud = m.value("baud").toInt(19200);
    c.modbusParity = m.value("parity").toString("N");
    c.modbusStopBits = m.value("stop_bits").toInt(1);
    const QJsonObject p = o.value("psu").toObject();
    c.psuPort = p.value("port").toString();
    c.psuBaud = p.value("baud").toInt(9600);
    c.psuTerminator = p.value("terminator").toString("\\n");
    c.intervalS = o.value("interval_s").toDouble(1);
    c.membraneAreaCm2 = o.value("membrane_area_cm2").toDouble(100);
    c.cellPairs = o.value("cell_pairs").toInt(10);
    return c;
}

StationConfig StationConfig::defaults() {
    // PCCell RED system 105: the RED box board (MCC s/n 02006BF3) and the JUMO transmitters (Modbus slaves 1, 2).
    // Conductivity/temperature board 02068B66, flow counter and power supply follow once their scaling is known.
    StationConfig c;
    auto mccCh = [](QString key, QString label, QString unit, int input, double gain) {
        Channel ch;
        ch.key = key;
        ch.label = label;
        ch.unit = unit;
        ch.source = Channel::Source::Mcc;
        ch.box = QStringLiteral("02006BF3");
        ch.input = input;
        ch.rangeVolts = 0;  // automatic
        ch.gain = gain;
        return ch;
    };
    auto jumo = [](QString key, QString label, QString unit, int slave, int address) {
        Channel ch;
        ch.key = key;
        ch.label = label;
        ch.unit = unit;
        ch.source = Channel::Source::Modbus;
        ch.slave = slave;
        ch.function = 3;
        ch.address = address;
        return ch;
    };
    c.channels = {mccCh("U", "Stack voltage", "mV", 2, 1000),
                  mccCh("Ref1", "Reference electrode 1", "mV", 0, 1000),
                  mccCh("Ref2", "Reference electrode 2", "mV", 1, 1000),
                  jumo("kappa_1", "Conductivity 1", "mS/cm", 1, 0x2002),
                  jumo("T_1", "Temperature 1", "°C", 1, 0x2102),
                  jumo("kappa_2", "Conductivity 2", "mS/cm", 2, 0x2002),
                  jumo("T_2", "Temperature 2", "°C", 2, 0x2102)};
    return c;
}

bool StationConfig::save(const QString& path, QString* err) const {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (err) *err = f.errorString();
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson());
    if (!f.commit()) {
        if (err) *err = f.errorString();
        return false;
    }
    return true;
}

bool StationConfig::load(const QString& path, StationConfig* cfg, QString* err) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (err) *err = f.errorString();
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument d = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!d.isObject()) {
        if (err) *err = pe.errorString();
        return false;
    }
    *cfg = fromJson(d.object());
    return true;
}

int StationConfig::indexOf(const QString& key) const {
    for (int i = 0; i < channels.size(); ++i)
        if (channels[i].key == key) return i;
    return -1;
}

Station::Station() = default;
Station::~Station() { disconnect(); }

static QString unescape(QString s) {
    return s.replace(QLatin1String("\\r"), QLatin1String("\r")).replace(QLatin1String("\\n"), QLatin1String("\n"));
}

bool Station::connect(const StationConfig& cfg, bool simulate, QString* err) {
    disconnect();
    cfg_ = cfg;
    simulate_ = simulate;
    sim_.cellPairs = cfg.cellPairs;
    if (simulate) {
        connected_ = true;
        return true;
    }
    QStringList problems;
    bool needModbus = false, needPsu = false;
    for (const Channel& c : cfg.channels) {
        if (c.source == Channel::Source::Modbus) needModbus = true;
        if (c.source == Channel::Source::Psu) needPsu = true;
        if (c.source != Channel::Source::Mcc || boards_.count(c.box)) continue;
        auto b = std::make_unique<mcc::Board>();
        QString e;
        if (!b->open(c.box, &e)) problems << e;
        else boards_[c.box] = std::move(b);
    }
    QString e;
    if (needModbus) {
        const char parity = cfg.modbusParity.isEmpty() ? 'N' : cfg.modbusParity.at(0).toLatin1();
        if (cfg.modbusPort.isEmpty()) problems << QStringLiteral("Conductivity meters: no port chosen");
        else if (!modbus_.open(cfg.modbusPort, cfg.modbusBaud, parity, cfg.modbusStopBits, &e)) problems << e;
    }
    if (needPsu) {
        psu_.terminator = unescape(cfg.psuTerminator);
        if (cfg.psuPort.isEmpty()) problems << QStringLiteral("Power supply: no port chosen");
        else if (!psu_.open(cfg.psuPort, cfg.psuBaud, &e)) problems << e;
    }
    if (!problems.isEmpty()) {
        if (err) *err = problems.join(QLatin1String("; "));
        disconnect();
        return false;
    }
    connected_ = true;
    return true;
}

void Station::disconnect() {
    boards_.clear();
    modbus_.close();
    psu_.close();
    connected_ = false;
}

// one MCC reading; range 0 = automatic: measure at ±10 V, then again in the smallest range that holds the value
static bool readMcc(mcc::Board& b, const Channel& c, double* v, QString* e) {
    const auto mode = c.differential ? mcc::InputMode::Differential : mcc::InputMode::SingleEnded;
    if (c.rangeVolts > 0 || !c.differential) return b.readVolts(c.input, mode, c.rangeVolts > 0 ? c.rangeVolts : 10, v, e);
    if (!b.readVolts(c.input, mode, 10, v, e)) return false;
    for (double r : {1.0, 2.0, 5.0}) {
        if (std::abs(*v) < 0.9 * r) return b.readVolts(c.input, mode, r, v, e);
    }
    return true;
}

QVector<double> Station::read(double t, QStringList* errors) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    QVector<double> out(cfg_.channels.size(), nan);
    for (int i = 0; i < cfg_.channels.size(); ++i) {
        const Channel& c = cfg_.channels[i];
        if (simulate_) {
            out[i] = sim_.value(c.key, t);
            continue;
        }
        double raw = nan;
        QString e;
        bool ok = false;
        switch (c.source) {
        case Channel::Source::Mcc: {
            auto it = boards_.find(c.box);
            if (it == boards_.end()) e = QStringLiteral("Box %1 not open").arg(c.box);
            else
                ok = readMcc(*it->second, c, &raw, &e);
            break;
        }
        case Channel::Source::Modbus: {
            QVector<quint16> regs;
            ok = modbus_.read(quint8(c.slave), quint8(c.function), quint16(c.address), 2, &regs, &e);
            if (ok) raw = modbus::toFloat(regs[0], regs[1], c.highWordFirst);
            break;
        }
        case Channel::Source::Psu: {
            QString reply;
            ok = psu_.query(c.query, &reply, &e) && Psu::number(reply, &raw);
            if (!ok && e.isEmpty()) e = QStringLiteral("Power supply: unreadable reply");
            break;
        }
        }
        if (ok) out[i] = c.gain * raw + c.offset;
        else if (errors) errors->append(QStringLiteral("%1: %2").arg(c.label, e));
    }
    return out;
}
