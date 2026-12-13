#include "core/psu.h"

#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSerialPort>
#include <algorithm>
#include <cmath>

Psu::Psu() = default;
Psu::~Psu() { close(); }

bool Psu::open(const QString& name, int baud, QString* err) {
    close();
    port_ = std::make_unique<QSerialPort>();
    port_->setPortName(name);
    port_->setBaudRate(baud);
    port_->setDataBits(QSerialPort::Data8);
    port_->setParity(QSerialPort::NoParity);
    port_->setStopBits(QSerialPort::OneStop);
    port_->setFlowControl(QSerialPort::NoFlowControl);
    if (!port_->open(QIODevice::ReadWrite)) {
        if (err) *err = QStringLiteral("%1: %2").arg(name, port_->errorString());
        port_.reset();
        return false;
    }
    return true;
}

void Psu::close() {
    if (port_) port_->close();
    port_.reset();
}

bool Psu::isOpen() const { return port_ && port_->isOpen(); }

bool Psu::command(const QString& text, QString* err) {
    if (!isOpen()) {
        if (err) *err = QStringLiteral("Power supply not connected");
        return false;
    }
    port_->write((text + terminator).toLatin1());
    if (!port_->waitForBytesWritten(timeoutMs)) {
        if (err) *err = QStringLiteral("Power supply: write timed out");
        return false;
    }
    return true;
}

bool Psu::query(const QString& text, QString* reply, QString* err) {
    if (!isOpen()) {
        if (err) *err = QStringLiteral("Power supply not connected");
        return false;
    }
    port_->clear(QSerialPort::Input);
    if (!command(text, err)) return false;
    const QByteArray end = terminator.toLatin1().right(1);
    QByteArray buf;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs) {
        if (port_->waitForReadyRead(20)) buf += port_->readAll();
        if (buf.endsWith(end) || buf.endsWith('\r') || buf.endsWith('\n')) break;
    }
    if (buf.isEmpty()) {
        if (err) *err = QStringLiteral("Power supply: no reply to %1").arg(text);
        return false;
    }
    *reply = QString::fromLatin1(buf).trimmed();
    return true;
}

bool Psu::number(const QString& reply, double* value) {
    static const QRegularExpression re(QStringLiteral(R"([-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?)"));
    const auto m = re.match(reply);
    if (!m.hasMatch()) return false;
    bool ok = false;
    *value = m.captured(0).toDouble(&ok);
    return ok;
}

bool Psu::manson(const QString& reply, double* volts, double* amps) {
    const QString r = reply.trimmed();
    if (r.size() < 8) return false;
    bool ok1 = false, ok2 = false;
    const int v = r.left(4).toInt(&ok1), a = r.mid(4, 4).toInt(&ok2);
    if (!ok1 || !ok2) return false;
    *volts = v / 100.0;
    *amps = a / 100.0;
    return true;
}

QString Psu::mansonValue(double v) {
    const int n = std::clamp(int(std::lround(v * 10)), 0, 999);
    return QStringLiteral("%1").arg(n, 3, 10, QChar('0'));
}
