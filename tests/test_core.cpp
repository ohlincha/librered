#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

#include "core/datalog.h"
#include "core/modbus.h"
#include "core/psu.h"
#include "core/station.h"
#include "core/victor.h"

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
        const Channel& k = d.channels[d.indexOf("kappa_2")];
        QCOMPARE(k.kind, QStringLiteral("conductivity"));
        QCOMPARE(k.rangeFactors, QList<double>({100, 20, 2, 0.2}));
        QCOMPARE(k.rangeShift, 2);
        QCOMPARE(d.channels[d.indexOf("Rload")].dial.size(), 6);
        QCOMPARE(d.channels[0].rangeVolts, 0.0);
        Station s;
        QVERIFY(s.connect(d, true, &e));
        QStringList errors;
        const QVector<double> v = s.read(1, &errors);
        QVERIFY(errors.isEmpty());
        for (double x : v) QVERIFY(!std::isnan(x));
    }
    void realStationWithoutPorts() {
        StationConfig c;
        Channel j;
        j.key = "kappa_1";
        j.source = Channel::Source::Modbus;
        j.function = 3;
        j.address = 0x2002;
        c.channels = {j};
        Station s;
        QString e;
        QVERIFY(s.connect(c, false, &e));  // runs without it
        QVERIFY(e.contains("no port chosen"));
        QStringList errors;
        const QVector<double> v = s.read(0, &errors);
        QVERIFY(std::isnan(v[0]));  // empty, never made up
        QCOMPARE(errors.size(), 1);
    }
    void dial() {
        const StationConfig c = StationConfig::defaults();
        const Channel& d = c.channels[c.indexOf("Rload")];
        // the voltages measured at each position on system 105
        QCOMPARE(dialOhm(d, 0.000), 0.0);
        QCOMPARE(dialOhm(d, 0.0488), 5.0);
        QCOMPARE(dialOhm(d, 0.210), 20.0);
        QCOMPARE(dialOhm(d, 0.784), 80.0);
        QVERIFY(std::isinf(dialOhm(d, 1.519)));
        QCOMPARE(dialOhm(d, 9.56), 2.0);
    }
    void manson() {
        double v = 0, a = 0;
        QVERIFY(Psu::manson("123400560", &v, &a));
        QCOMPARE(v, 12.34);
        QCOMPARE(a, 0.56);
        QVERIFY(!Psu::manson("OK", &v, &a));
        QCOMPARE(Psu::mansonValue(12.3), QStringLiteral("123"));
        QCOMPARE(Psu::mansonValue(0.5), QStringLiteral("005"));
    }
    void derived() {
        Station s;
        QString e;
        StationConfig c = StationConfig::defaults();
        QVERIFY(s.connect(c, true, &e));
        QVector<double> v(c.channels.size(), 0);
        v[c.indexOf("U")] = 1000;  // mV
        v[c.indexOf("Rload")] = 5;
        const QVector<double> d = s.derive(v);
        QCOMPARE(s.derivedKeys(), QStringList({"I_load", "P", "P_density"}));
        QCOMPARE(d[0], 200.0);   // mA
        QCOMPARE(d[1], 200.0);   // mW
        QVERIFY(std::abs(d[2] - 0.2 / (2 * 10 * 64e-4)) < 1e-9);  // W/m2
        v[c.indexOf("Rload")] = std::numeric_limits<double>::infinity();
        QCOMPARE(s.derive(v)[1], 0.0);
    }
    void victorDecode() {
        // FS9922 packet for "-1.234 V DC": sign, 4 digits, space, decimal point '1' (3 decimals), flags, CR LF
        QByteArray pkt("-1234 1", 7);
        pkt.append(char(0x30));  // b7: AUTO + DC
        pkt.append(char(0x00));  // b8
        pkt.append(char(0x00));  // b9: no prefix
        pkt.append(char(0x80));  // b10: volt
        pkt.append(char(0x00));
        pkt.append("\r\n");
        // scramble it the way the cable does, then check the round trip
        const char key[] = "jodenxunickxia";
        const int sh[14] = {6, 13, 5, 11, 2, 7, 9, 8, 3, 10, 12, 0, 4, 1};
        auto rev = [](quint8 b) {
            quint8 r = 0;
            for (int i = 0; i < 8; ++i)
                if (b & (1 << i)) r |= quint8(1 << (7 - i));
            return r;
        };
        QByteArray raw(14, 0);
        for (int i = 0; i < 14; ++i) raw[i] = char(quint8(rev(quint8(pkt[13 - sh[i]])) + quint8(key[i])));
        QCOMPARE(victor::unscramble(raw), pkt);
        victor::Reading r;
        QString e;
        QVERIFY2(victor::decode(pkt, &r, &e), qPrintable(e));
        QCOMPARE(r.value, -1.234);
        QCOMPARE(r.unit, QStringLiteral("V"));
        QVERIFY(r.dc);
        QCOMPARE(r.display, QStringLiteral("-1.234 V"));
        pkt[9] = char(0x40);  // milli
        QVERIFY(victor::decode(pkt, &r, &e));
        QVERIFY(std::abs(r.value + 0.001234) < 1e-12);
        QVERIFY(victor::unscramble(QByteArray(14, 0)).isEmpty());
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
