#pragma once
// Laboratory power supply over a serial port (USB-serial adapter): text commands, one per line.
// Blocking calls: use from the station's worker thread.
#include <QString>
#include <memory>

class QSerialPort;

class Psu {
public:
    Psu();
    ~Psu();
    bool open(const QString& port, int baud, QString* err);
    void close();
    bool isOpen() const;
    bool command(const QString& text, QString* err);
    bool query(const QString& text, QString* reply, QString* err);
    // the first number in a reply ("12.034", "+1.2034E+01", "U=12.03V")
    static bool number(const QString& reply, double* value);
    // Manson GETD reply "VVVVIIIIS": volts and amperes (hundredths)
    static bool manson(const QString& reply, double* volts, double* amps);
    // Manson set value: three digits, tenths ("VOLT123" = 12.3 V)
    static QString mansonValue(double v);
    QString terminator = QStringLiteral("\n");
    int timeoutMs = 1000;

private:
    std::unique_ptr<QSerialPort> port_;
};
