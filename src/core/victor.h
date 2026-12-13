#pragma once
// VICTOR USB multimeters (70C, 86C, 86D… with the USB-HID cable, USB 1244:d237): a scrambled FS9922-DMM4
// stream. Decoding as in victor-dmm (github.com/ohlincha/victor-dmm), after libsigrok.
// Linux: hidraw (needs the udev rule from victor-dmm); Windows: hid.dll; macOS: IOKit.
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

namespace victor {

struct Reading {
    double value = 0;  // SI base unit; ±inf = overload
    QString unit;      // "V", "A", "Ohm", "Hz", "F", "°C", "%", "hFE"
    QString display;   // as on the meter, e.g. "12.34 mV"
    bool dc = false, ac = false, hold = false;
};

// a 14-byte HID report -> the FS9922 packet; empty for the all-zero reports the cable sends now and then
QByteArray unscramble(const QByteArray& report);
bool decode(const QByteArray& packet, Reading* r, QString* err);

struct Device {
    QString path;
    QString name;
};
QList<Device> devices();

class Meter {
public:
    Meter();
    ~Meter();
    // path empty: the first meter found
    bool open(const QString& path, QString* err);
    void close();
    bool isOpen() const { return running_; }
    // the newest reading, if it is at most maxAgeMs old
    bool latest(Reading* r, int maxAgeMs, QString* err) const;
    QString path() const { return path_; }

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
    std::thread thread_;
    std::atomic<bool> running_{false}, stop_{false};
    mutable std::mutex m_;
    Reading last_;
    qint64 lastMs_ = 0;
    QString error_, path_;
    void run();
};

}  // namespace victor
