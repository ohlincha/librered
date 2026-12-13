#include "core/station.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QThread>
#include <cmath>
#include <limits>

static QString sourceName(Channel::Source s) {
    switch (s) {
    case Channel::Source::Mcc: return QStringLiteral("mcc");
    case Channel::Source::Modbus: return QStringLiteral("modbus");
    case Channel::Source::Psu: return QStringLiteral("psu");
    case Channel::Source::Dmm: return QStringLiteral("dmm");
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
        o.insert("field", field);
        break;
    case Source::Dmm:
        o.insert("meter", meter);
        o.insert("meter_unit", meterUnit);
        break;
    }
    if (kind != QLatin1String("linear")) o.insert("kind", kind);
    if (!dial.isEmpty()) {
        QJsonArray a;
        for (const auto& d : dial) a.append(QJsonArray{d.first, d.second});
        o.insert("dial", a);
    }
    if (!rangeFactors.isEmpty()) {
        QJsonArray a;
        for (double f : rangeFactors) a.append(f);
        o.insert("range_factors", a);
        o.insert("range_shift", rangeShift);
    }
    return o;
}

Channel Channel::fromJson(const QJsonObject& o) {
    Channel c;
    c.key = o.value("key").toString();
    c.label = o.value("label").toString(c.key);
    c.unit = o.value("unit").toString();
    const QString s = o.value("source").toString();
    c.source = s == QLatin1String("modbus") ? Source::Modbus
             : s == QLatin1String("psu")    ? Source::Psu
             : s == QLatin1String("dmm")    ? Source::Dmm
                                            : Source::Mcc;
    c.meter = o.value("meter").toString();
    c.meterUnit = o.value("meter_unit").toString("V");
    c.box = o.value("box").toString();
    c.input = o.value("input").toInt();
    c.differential = o.value("differential").toBool(true);
    c.rangeVolts = o.value("range_v").toDouble(10);
    c.slave = o.value("slave").toInt(1);
    c.function = o.value("function").toInt(4);
    c.address = o.value("address").toInt();
    c.highWordFirst = o.value("high_word_first").toBool(true);
    c.query = o.value("query").toString();
    c.field = o.value("field").toInt();
    c.kind = o.value("kind").toString("linear");
    for (const auto& v : o.value("dial").toArray()) {
        const QJsonArray p = v.toArray();
        c.dial.append({p.at(0).toDouble(), p.at(1).toDouble()});
    }
    for (const auto& v : o.value("range_factors").toArray()) c.rangeFactors.append(v.toDouble());
    c.rangeShift = o.value("range_shift").toInt();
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
    c.membraneAreaCm2 = o.value("membrane_area_cm2").toDouble(64);
    c.cellPairs = o.value("cell_pairs").toInt(10);
    return c;
}

StationConfig StationConfig::defaults() {
    // PCCell RED system 105: RED box board (MCC s/n 02006BF3), conductivity/temperature board (02068B66),
    // Manson power supply (ED mode). Calibration factors are 1 until the system's own values are entered.
    StationConfig c;
    auto mccCh = [](QString key, QString label, QString unit, QString box, int input, double gain, double offset) {
        Channel ch;
        ch.key = key;
        ch.label = label;
        ch.unit = unit;
        ch.source = Channel::Source::Mcc;
        ch.box = box;
        ch.input = input;
        ch.rangeVolts = 0;  // automatic
        ch.gain = gain;
        ch.offset = offset;
        return ch;
    };
    const QString red = QStringLiteral("02006BF3"), cond = QStringLiteral("02068B66");
    Channel dial = mccCh("Rload", "Load resistance", "ohm", red, 3, 1, 0);
    dial.kind = QStringLiteral("dial");
    // measured on system 105 (2026-12-13): 0 Ω 0.000 V, 5 Ω 0.049 V, 20 Ω 0.210 V, 80 Ω 0.784 V, ∞ 1.519 V,
    // 2 Ω 9.56 V; thresholds halfway between neighbours
    dial.dial = {{-100, 0}, {0.025, 5}, {0.13, 20}, {0.5, 80}, {1.15, -1}, {5, 2}};
    Channel k1 = mccCh("kappa_1", "Conductivity 1", "mS/cm", cond, 0, 1.15, 0);
    k1.kind = QStringLiteral("conductivity");
    // widest first: 1000, 200, 20, 2 mS/cm (with the 1.15 gain: full scale 1150, 230, 23, 2.3)
    k1.rangeFactors = {100, 20, 2, 0.2};
    k1.rangeShift = 0;
    Channel k2 = k1;
    k2.key = QStringLiteral("kappa_2");
    k2.label = QStringLiteral("Conductivity 2");
    k2.input = 1;
    k2.rangeShift = 2;
    c.channels = {mccCh("U", "Stack voltage", "mV", red, 2, 1000, 0),
                  dial,
                  mccCh("Ref1", "Reference electrode 1", "mV", red, 0, 300, -1500),
                  mccCh("Ref2", "Reference electrode 2", "mV", red, 1, 300, -1500),
                  k1,
                  k2,
                  mccCh("T_1", "Temperature 1", "°C", cond, 2, 10, 0),
                  mccCh("T_2", "Temperature 2", "°C", cond, 3, 10, 0)};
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
    // Opens whatever is there. A missing box or port leaves its channels empty (never filled with made-up values),
    // and is tried again every 10 s while reading; a run can go on with another meter for the missing quantity.
    disconnect();
    cfg_ = cfg;
    simulate_ = simulate;
    sim_.cellPairs = cfg.cellPairs;
    connected_ = true;
    if (simulate) return true;
    for (const Channel& c : cfg.channels) {
        if (c.source == Channel::Source::Mcc && !boards_.count(c.box)) {
            boards_[c.box] = std::make_unique<mcc::Board>();
            retry_[c.box].invalidate();
        }
        if (c.source == Channel::Source::Modbus) retry_[QStringLiteral("modbus")].invalidate();
        if (c.source == Channel::Source::Psu) retry_[QStringLiteral("psu")].invalidate();
        if (c.source == Channel::Source::Dmm) retry_[QStringLiteral("dmm")].invalidate();
    }
    reopen(true);
    if (err) *err = missing().join(QLatin1String("; "));
    return true;
}

void Station::reopen(bool now) {
    for (auto& [name, timer] : retry_) {
        if (!now && timer.isValid() && timer.elapsed() < 10000) continue;
        QString e;
        if (name == QLatin1String("modbus")) {
            if (modbus_.isOpen()) continue;
            const char parity = cfg_.modbusParity.isEmpty() ? 'N' : cfg_.modbusParity.at(0).toLatin1();
            if (cfg_.modbusPort.isEmpty()) e = QStringLiteral("Conductivity meters: no port chosen");
            else modbus_.open(cfg_.modbusPort, cfg_.modbusBaud, parity, cfg_.modbusStopBits, &e);
        } else if (name == QLatin1String("psu")) {
            if (psu_.isOpen()) continue;
            psu_.terminator = unescape(cfg_.psuTerminator);
            if (cfg_.psuPort.isEmpty()) e = QStringLiteral("Power supply: no port chosen");
            else psu_.open(cfg_.psuPort, cfg_.psuBaud, &e);
        } else if (name == QLatin1String("dmm")) {
            if (meter_.isOpen()) continue;
            QString path;
            for (const Channel& c : cfg_.channels)
                if (c.source == Channel::Source::Dmm && !c.meter.isEmpty()) path = c.meter;
            meter_.open(path, &e);
        } else {
            mcc::Board& b = *boards_[name];
            if (b.isOpen()) continue;
            if (b.open(name, &e)) rangeCode_.clear();  // a re-opened box starts again in the widest range
        }
        problems_[name] = e;
        timer.start();
    }
}

QStringList Station::missing() const {
    QStringList out;
    for (const auto& [name, e] : problems_)
        if (!e.isEmpty()) out << e;
    return out;
}

QStringList Station::missingNames() const {
    QStringList out;
    for (const auto& [name, e] : problems_)
        if (!e.isEmpty()) out << name;
    return out;
}

void Station::disconnect() {
    boards_.clear();
    meter_.close();
    retry_.clear();
    problems_.clear();
    rangeCode_.clear();
    portB_ = 0;
    modbus_.close();
    psu_.close();
    connected_ = false;
}

// the load-resistance dial: volts -> ohm; infinity when open
// the code written to the board for range k (k = 0 widest): the PCCell box selects 1000/200/20/2 with 0/1/2/3
static int rangeCodeBits(const Channel&, int k) { return k & 3; }

double dialOhm(const Channel& c, double volts) {
    double ohm = std::numeric_limits<double>::quiet_NaN();
    for (const auto& d : c.dial)
        if (volts > d.first) ohm = d.second;
    return ohm < 0 ? std::numeric_limits<double>::infinity() : ohm;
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
    if (!simulate_) reopen(false);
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
            if (it == boards_.end() || !it->second->isOpen()) e = QStringLiteral("box %1 not connected").arg(c.box);
            else if (c.kind == QLatin1String("conductivity")) {
                ok = readConductivity(i, *it->second, &raw, &e);
                if (ok) {
                    out[i] = raw;
                    continue;
                }
            }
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
        case Channel::Source::Dmm: {
            victor::Reading r;
            ok = meter_.isOpen() && meter_.latest(&r, 3000, &e);
            if (!meter_.isOpen()) e = QStringLiteral("multimeter not connected");
            if (ok && r.unit != c.meterUnit) {
                ok = false;
                e = QStringLiteral("multimeter set to %1, not %2").arg(r.unit.isEmpty() ? QStringLiteral("?") : r.unit,
                                                                       c.meterUnit);
            }
            if (ok) raw = r.value;
            break;
        }
        case Channel::Source::Psu: {
            QString reply;
            if (c.query.compare(QLatin1String("GETD"), Qt::CaseInsensitive) == 0) {
                double v = 0, a = 0;
                ok = psu_.query(c.query, &reply, &e) && Psu::manson(reply, &v, &a);
                raw = c.field == 1 ? a : v;
            } else {
                ok = psu_.query(c.query, &reply, &e) && Psu::number(reply, &raw);
            }
            if (!ok && e.isEmpty()) e = QStringLiteral("Power supply: unreadable reply");
            break;
        }
        }
        if (ok && c.kind == QLatin1String("dial")) out[i] = dialOhm(c, raw);
        else if (ok) out[i] = c.gain * raw + c.offset;
        else if (errors) errors->append(QStringLiteral("%1: %2").arg(c.label, e));
    }
    return out;
}

bool Station::readConductivity(int index, mcc::Board& b, double* value, QString* e) {
    // Range codes 0..n-1 run from the widest range down; rangeFactors[code] (mS/cm per volt before gain) and the
    // full scale of each range is 10 V * gain * factor. Starts in the widest range; switches down below 95 % of
    // the next range's full scale and up above 97.5 % of the current one, then waits for the transmitter to settle
    // and measures again, so no reading is taken mid-switch.
    const Channel& c = cfg_.channels[index];
    const int n = int(c.rangeFactors.size());
    if (n == 0) {
        double v = 0;
        if (!readMcc(b, c, &v, e)) return false;
        *value = c.gain * v + c.offset;
        return true;
    }
    auto it = rangeCode_.find(index);
    if (it == rangeCode_.end()) {
        it = rangeCode_.emplace(index, 0).first;
        portB_ = quint8(portB_ & ~(3 << c.rangeShift));
        if (!b.writePort(1, portB_, e)) return false;
        QThread::msleep(settleMs);
    }
    int& code = it->second;
    auto fullScale = [&](int k) { return 10 * c.gain * c.rangeFactors[k]; };
    for (int attempt = 0; attempt <= n; ++attempt) {
        double v = 0;
        if (!readMcc(b, c, &v, e)) return false;
        const double val = v * c.gain * c.rangeFactors[code] + c.offset;
        int next = code;
        if (code + 1 < n && val < 0.95 * fullScale(code + 1)) next = code + 1;
        else if (code > 0 && val > 0.975 * fullScale(code)) next = code - 1;
        if (next == code || attempt == n) {
            *value = val;
            return true;
        }
        code = next;
        portB_ = quint8((portB_ & ~(3 << c.rangeShift)) | (rangeCodeBits(c, code) << c.rangeShift));
        if (!b.writePort(1, portB_, e)) return false;
        QThread::msleep(settleMs);
    }
    return false;
}

QStringList Station::derivedKeys() const {
    if (cfg_.indexOf("U") < 0 || cfg_.indexOf("Rload") < 0) return {};
    return {QStringLiteral("I_load"), QStringLiteral("P"), QStringLiteral("P_density")};
}

QStringList Station::derivedUnits() const {
    if (derivedKeys().isEmpty()) return {};
    return {QStringLiteral("mA"), QStringLiteral("mW"), QStringLiteral("W/m2")};
}

QVector<double> Station::derive(const QVector<double>& v) const {
    const int iu = cfg_.indexOf("U"), ir = cfg_.indexOf("Rload");
    if (iu < 0 || ir < 0) return {};
    const double u = v.value(iu) / 1000;  // V
    const double r = v.value(ir);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    if (std::isnan(u) || std::isnan(r)) return {nan, nan, nan};
    if (r <= 0) return {nan, nan, nan};  // short circuit: the current is not known from U and R
    const double i = std::isinf(r) ? 0 : u / r;  // A
    const double p = u * i;                      // W
    // per total membrane area (2 membranes per cell pair)
    const double area = 2.0 * cfg_.cellPairs * cfg_.membraneAreaCm2 * 1e-4;  // m2
    return {i * 1000, p * 1000, area > 0 ? p / area : nan};
}
