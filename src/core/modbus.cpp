#include "core/modbus.h"

#include <QElapsedTimer>
#include <QSerialPort>
#include <QThread>
#include <cstring>

namespace modbus {

quint16 crc16(const QByteArray& frame) {
    quint16 crc = 0xFFFF;
    for (char c : frame) {
        crc ^= quint8(c);
        for (int i = 0; i < 8; ++i) crc = (crc & 1) ? quint16((crc >> 1) ^ 0xA001) : quint16(crc >> 1);
    }
    return crc;
}

static void appendCrc(QByteArray& f) {
    const quint16 c = crc16(f);
    f.append(char(c & 0xFF));
    f.append(char(c >> 8));
}

QByteArray request(quint8 slave, quint8 function, quint16 address, quint16 count) {
    QByteArray f;
    f.append(char(slave));
    f.append(char(function));
    f.append(char(address >> 8));
    f.append(char(address & 0xFF));
    f.append(char(count >> 8));
    f.append(char(count & 0xFF));
    appendCrc(f);
    return f;
}

bool parseRegisters(const QByteArray& r, quint8 slave, quint8 function, quint16 count, QVector<quint16>* regs,
                    QString* err) {
    auto fail = [&](const QString& m) {
        if (err) *err = m;
        return false;
    };
    if (r.size() < 5) return fail(QStringLiteral("Short reply"));
    if (quint8(r[0]) != slave) return fail(QStringLiteral("Reply from address %1").arg(quint8(r[0])));
    if (quint8(r[1]) == (function | 0x80)) {
        if (crc16(r.left(3)) != quint16(quint8(r[3]) | (quint8(r[4]) << 8))) return fail(QStringLiteral("CRC error"));
        return fail(QStringLiteral("Modbus exception %1").arg(quint8(r[2])));
    }
    if (quint8(r[1]) != function) return fail(QStringLiteral("Unexpected function %1").arg(quint8(r[1])));
    const int n = quint8(r[2]);
    if (n != count * 2 || r.size() < 3 + n + 2) return fail(QStringLiteral("Short reply"));
    const QByteArray body = r.left(3 + n);
    if (crc16(body) != quint16(quint8(r[3 + n]) | (quint8(r[4 + n]) << 8))) return fail(QStringLiteral("CRC error"));
    regs->resize(count);
    for (int i = 0; i < count; ++i) (*regs)[i] = quint16((quint8(r[3 + 2 * i]) << 8) | quint8(r[4 + 2 * i]));
    return true;
}

float toFloat(quint16 a, quint16 b, bool highWordFirst) {
    const quint32 bits = highWordFirst ? (quint32(a) << 16) | b : (quint32(b) << 16) | a;
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

Master::Master() = default;
Master::~Master() { close(); }

bool Master::open(const QString& name, int baud, char parity, int stopBits, QString* err) {
    close();
    port_ = std::make_unique<QSerialPort>();
    port_->setPortName(name);
    port_->setBaudRate(baud);
    port_->setDataBits(QSerialPort::Data8);
    port_->setParity(parity == 'E' ? QSerialPort::EvenParity : parity == 'O' ? QSerialPort::OddParity
                                                                               : QSerialPort::NoParity);
    port_->setStopBits(stopBits == 2 ? QSerialPort::TwoStop : QSerialPort::OneStop);
    port_->setFlowControl(QSerialPort::NoFlowControl);
    if (!port_->open(QIODevice::ReadWrite)) {
        if (err) *err = QStringLiteral("%1: %2").arg(name, port_->errorString());
        port_.reset();
        return false;
    }
    baud_ = baud;
    return true;
}

void Master::close() {
    if (port_) port_->close();
    port_.reset();
}

bool Master::isOpen() const { return port_ && port_->isOpen(); }

bool Master::read(quint8 slave, quint8 function, quint16 address, quint16 count, QVector<quint16>* regs,
                  QString* err) {
    if (!isOpen()) {
        if (err) *err = QStringLiteral("Port not open");
        return false;
    }
    const QByteArray req = request(slave, function, address, count);
    const int expected = 5 + 2 * count;
    // the 3.5-character silence that separates RTU frames, at least 2 ms
    const int gapMs = std::max(2, int(3.5 * 11 * 1000 / baud_) + 1);
    QString last;
    for (int attempt = 0; attempt <= retries; ++attempt) {
        port_->clear();
        QThread::msleep(gapMs);
        port_->write(req);
        port_->waitForBytesWritten(timeoutMs);
        QByteArray reply;
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < timeoutMs) {
            if (port_->waitForReadyRead(20)) reply += port_->readAll();
            if (reply.size() >= expected) break;
            if (reply.size() >= 5 && (quint8(reply[1]) & 0x80)) break;  // exception reply
        }
        if (reply.isEmpty()) {
            last = QStringLiteral("No reply from address %1").arg(slave);
            continue;
        }
        if (parseRegisters(reply, slave, function, count, regs, &last)) return true;
    }
    if (err) *err = last;
    return false;
}

}  // namespace modbus
