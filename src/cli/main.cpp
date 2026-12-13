// LibreREDCLI: devices, readings and a simulated run from the command line. Output is JSON.
//
//   LibreREDCLI devices                       MCC boxes (by serial number) and serial ports (with USB ids)
//   LibreREDCLI station [--out FILE]          writes the default station file (channels, ports)
//   LibreREDCLI read [--station FILE] [--simulate]
//        one reading of every channel
//   LibreREDCLI simulate [--seconds N] [--interval S] [--load OHM] [--out FILE.csv]
//        a simulated run (in simulated time), written as a measurement file when --out is given
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSerialPortInfo>
#include <QTextStream>
#include <cmath>

#include "core/datalog.h"
#include "core/mccdaq.h"
#include "core/station.h"
#include "core/victor.h"

static int print(const QJsonObject& o) {
    QTextStream(stdout) << QJsonDocument(o).toJson(QJsonDocument::Compact) << "\n";
    return o.value("ok").toBool() ? 0 : 1;
}
static QJsonObject fail(const QString& e) { return {{"ok", false}, {"error", e}}; }
static QString opt(const QStringList& a, const QString& name, const QString& def = {}) {
    const int i = a.indexOf(name);
    return i >= 0 && i + 1 < a.size() ? a[i + 1] : def;
}
static QJsonValue num(double v) { return std::isnan(v) ? QJsonValue() : std::isinf(v) ? QJsonValue("open") : QJsonValue(v); }

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments().mid(1);
    const QString cmd = a.value(0);

    if (cmd == QLatin1String("devices")) {
        QJsonObject o{{"ok", true}};
        QString e;
        QJsonArray boxes;
        mcc::Library& lib = mcc::Library::instance();
        if (lib.available()) {
            for (const auto& d : lib.devices(&e))
                boxes.append(QJsonObject{{"product", d.product}, {"serial", d.uniqueId}});
        } else {
            e = lib.error();
        }
        o.insert("mcc", boxes);
        if (!e.isEmpty()) o.insert("mcc_error", e);
        QJsonArray ports;
        for (const QSerialPortInfo& p : QSerialPortInfo::availablePorts()) {
            QJsonObject po{{"port", p.portName()}, {"description", p.description()},
                           {"manufacturer", p.manufacturer()}, {"serial", p.serialNumber()}};
            if (p.hasVendorIdentifier())
                po.insert("usb", QStringLiteral("%1:%2").arg(p.vendorIdentifier(), 4, 16, QChar('0'))
                                     .arg(p.productIdentifier(), 4, 16, QChar('0')));
            ports.append(po);
        }
        o.insert("serial_ports", ports);
        QJsonArray meters;
        for (const victor::Device& d : victor::devices()) meters.append(QJsonObject{{"path", d.path}, {"name", d.name}});
        o.insert("multimeters", meters);
        return print(o);
    }

    if (cmd == QLatin1String("station")) {
        const StationConfig c = StationConfig::defaults();
        const QString out = opt(a, "--out");
        if (out.isEmpty()) {
            QTextStream(stdout) << QJsonDocument(c.toJson()).toJson();
            return 0;
        }
        QString e;
        return print(c.save(out, &e) ? QJsonObject{{"ok", true}, {"file", out}} : fail(e));
    }

    if (cmd == QLatin1String("read")) {
        StationConfig c = StationConfig::defaults();
        QString e;
        const QString file = opt(a, "--station");
        if (!file.isEmpty() && !StationConfig::load(file, &c, &e)) return print(fail(e));
        Station s;
        if (!s.connect(c, a.contains("--simulate"), &e)) return print(fail(e));
        QStringList errors;
        const QVector<double> v = s.read(0, &errors);
        QJsonObject values;
        for (int i = 0; i < c.channels.size(); ++i) values.insert(c.channels[i].key, num(v[i]));
        QJsonObject o{{"ok", errors.isEmpty()}, {"values", values}};
        if (!errors.isEmpty()) o.insert("errors", QJsonArray::fromStringList(errors));
        return print(o);
    }

    if (cmd == QLatin1String("simulate")) {
        const double seconds = opt(a, "--seconds", "60").toDouble();
        const double interval = opt(a, "--interval", "1").toDouble();
        if (!(seconds > 0) || !(interval > 0)) return print(fail("--seconds and --interval must be positive"));
        StationConfig c = StationConfig::defaults();
        c.intervalS = interval;
        Station s;
        QString e;
        s.connect(c, true, &e);
        const QString load = opt(a, "--load");
        if (!load.isEmpty()) s.simulator().rLoad = load.toDouble();
        DataLog log;
        const QString out = opt(a, "--out");
        QStringList cols;
        for (const Channel& ch : c.channels) cols << QStringLiteral("%1_%2").arg(ch.key, ch.unit);
        for (int k = 0; k < s.derivedKeys().size(); ++k)
            cols << QStringLiteral("%1_%2").arg(s.derivedKeys()[k], s.derivedUnits()[k]);
        if (!out.isEmpty() && !log.open(out, {QStringLiteral("simulated")}, cols, &e)) return print(fail(e));
        int n = 0;
        QVector<double> last;
        for (double t = 0; t <= seconds + 1e-9; t += interval, ++n) {
            last = s.read(t, nullptr);
            if (log.isOpen()) log.append(t, last + s.derive(last));
        }
        QJsonObject values;
        for (int i = 0; i < c.channels.size(); ++i) values.insert(c.channels[i].key, num(last[i]));
        const QVector<double> dv = s.derive(last);
        for (int k = 0; k < dv.size(); ++k) values.insert(s.derivedKeys()[k], num(dv[k]));
        QJsonObject o{{"ok", true}, {"readings", n}, {"ocv_v", s.simulator().ocv()}, {"last", values}};
        if (log.isOpen()) o.insert("file", out);
        return print(o);
    }

    QTextStream(stderr) << "usage: LibreREDCLI devices | station [--out FILE] | read [--station FILE] [--simulate] | "
                           "simulate [--seconds N] [--interval S] [--load OHM] [--out FILE.csv]\n";
    return 2;
}
