#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

#include "core/datalog.h"
#include "core/modbus.h"
#include "core/psu.h"
#include "core/station.h"

class TestCore : public QObject {
    Q_OBJECT
private slots:
    void crc() {
        // read one holding register of slave 1 from address 0: the textbook frame 01 03 00 00 00 01 84 0A
        QCOMPARE(modbus::request(1, 3, 0, 1).toHex(), QByteArray("010300000001840a"));
    }
    void parseReply() {
        QByteArray r = QByteArray::fromHex("010404");
        r += QByteArray::fromHex("41C80000");  // 25.0 as float, high word first
        const quint16 c = modbus::crc16(r);
        r.append(char(c & 0xFF));
        r.append(char(c >> 8));
        QVector<quint16> regs;
        QString e;
        QVERIFY2(modbus::parseRegisters(r, 1, 4, 2, &regs, &e), qPrintable(e));
        QCOMPARE(modbus::toFloat(regs[0], regs[1], true), 25.0f);
        QCOMPARE(modbus::toFloat(regs[1], regs[0], false), 25.0f);
        r[5] = char(r[5] ^ 1);
        QVERIFY(!modbus::parseRegisters(r, 1, 4, 2, &regs, &e));
        QCOMPARE(e, QStringLiteral("CRC error"));
    }
    void exceptionReply() {
        QByteArray r = QByteArray::fromHex("018402");
        const quint16 c = modbus::crc16(r);
        r.append(char(c & 0xFF));
        r.append(char(c >> 8));
        QVector<quint16> regs;
        QString e;
        QVERIFY(!modbus::parseRegisters(r, 1, 4, 2, &regs, &e));
        QCOMPARE(e, QStringLiteral("Modbus exception 2"));
    }
    void psuNumbers() {
        double v = 0;
        QVERIFY(Psu::number("12.034", &v));
        QCOMPARE(v, 12.034);
        QVERIFY(Psu::number("+1.2034E+01", &v));
        QCOMPARE(v, 12.034);
        QVERIFY(Psu::number("U=-0.5V", &v));
        QCOMPARE(v, -0.5);
        QVERIFY(!Psu::number("OK", &v));
    }
    void simulator() {
        Simulator s;
        s.cellPairs = 10;
        s.permselectivity = 1;
        s.tempC = 25;
        s.cHigh = 0.5;
        s.cLow = 0.017;
        // 10 pairs * 2 * RT/F ln(29.4) = 1.737 V
        QVERIFY(std::abs(s.ocv() - 1.737) < 0.002);
        s.noise = 0;
        s.rLoad = s.rStack;  // matched load: half the OCV
        QVERIFY(std::abs(s.voltage(3) - s.ocv() / 2) < 1e-9);
        QVERIFY(std::abs(Simulator::conductivity(0.5) - 47) < 6);  // NaCl 0.5 M ≈ 47 mS/cm
    }
    void stationRoundTripAndSimulatedRead() {
        QTemporaryDir dir;
        const QString path = dir.filePath("station.json");
        StationConfig c = StationConfig::defaults();
        c.modbusPort = "COM9";
        c.channels[0].gain = 2.5;
        QString e;
        QVERIFY2(c.save(path, &e), qPrintable(e));
        StationConfig d;
        QVERIFY2(StationConfig::load(path, &d, &e), qPrintable(e));
        QCOMPARE(d.channels.size(), c.channels.size());
        QCOMPARE(d.channels[0].gain, 2.5);
        QCOMPARE(d.modbusPort, QStringLiteral("COM9"));
        QCOMPARE(int(d.channels[3].source), int(Channel::Source::Modbus));
        QCOMPARE(d.channels[3].address, 0x2002);
        QCOMPARE(d.channels[0].rangeVolts, 0.0);
        Station s;
        QVERIFY(s.connect(d, true, &e));
        QStringList errors;
        const QVector<double> v = s.read(1, &errors);
        QVERIFY(errors.isEmpty());
        for (double x : v) QVERIFY(!std::isnan(x));
    }
    void realStationWithoutPorts() {
        StationConfig c = StationConfig::defaults();
        c.channels.removeIf([](const Channel& ch) { return ch.source == Channel::Source::Mcc; });
        Station s;
        QString e;
        QVERIFY(!s.connect(c, false, &e));
        QVERIFY(e.contains("no port chosen"));
    }
    void dataLog() {
        QTemporaryDir dir;
        const QString path = dir.filePath("run.csv");
        DataLog log;
        QString e;
        QVERIFY2(log.open(path, {"sample: test"}, {"U_V", "I_A"}, &e), qPrintable(e));
        QVERIFY(log.append(0, {1.5, 0.25}));
        QVERIFY(log.append(1, {1.25, std::nan("")}));
        QVERIFY(!log.open(path, {}, {"x"}, &e));  // never overwrites a file
        log.close();
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QList<QByteArray> lines = f.readAll().split('\n');
        QVERIFY(lines[0].startsWith("# LibreRED"));
        QCOMPARE(lines[2], QByteArray("# sample: test"));
        QCOMPARE(lines[3], QByteArray("time_s,U_V,I_A"));
        QCOMPARE(lines[4], QByteArray("0.000,1.5,0.25"));
        QCOMPARE(lines[5], QByteArray("1.000,1.25,"));
    }
};

QTEST_MAIN(TestCore)
#include "test_core.moc"
