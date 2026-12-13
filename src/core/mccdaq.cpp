#include "core/mccdaq.h"

#include <QLibrary>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace mcc {

namespace {

// Descriptor layouts, as the two libraries define them (both 712 bytes on 64-bit, no padding).
struct UlDescriptor {
    char productName[64];
    unsigned int productId;
    int devInterface;
    char devString[64];
    char uniqueId[64];
    char reserved[512];
};
struct CbDescriptor {
    char productName[64];
    unsigned int productId;
    unsigned int interfaceType;
    char devString[64];
    char uniqueId[64];
    unsigned long long nuid;
    char reserved[512];
};

constexpr int kUsb = 1;  // USB interface, both libraries

// uldaq
using UlInventory = int (*)(int, UlDescriptor*, unsigned int*);
using UlCreate = long long (*)(UlDescriptor);
using UlHandleFn = int (*)(long long);
using UlAIn = int (*)(long long, int, int, int, int, double*);
using UlAOut = int (*)(long long, int, int, int, double);
using UlDConfig = int (*)(long long, int, int);
using UlDOut = int (*)(long long, int, unsigned long long);
using UlErrMsg = int (*)(int, char*);
// cbw (MCC Universal Library for Windows)
using CbIgnore = int (*)();
using CbInventory = int (*)(unsigned int, CbDescriptor*, int*);
using CbCreate = int (*)(int, CbDescriptor);
using CbRelease = int (*)(int);
using CbInputMode = int (*)(int, int);
using CbVIn = int (*)(int, int, int, float*, int);
using CbVOut = int (*)(int, int, int, float, int);
using CbDConfig = int (*)(int, int, int);
using CbDOut = int (*)(int, int, unsigned short);
using CbErrMsg = int (*)(int, char*);

enum Fn { Inventory, Create, Connect, Disconnect, Release, AIn, AOut, DConfig, DOut, ErrMsg, Ignore, InputModeFn };

int ulRange(double v) {
    if (v == 20) return 4;
    if (v == 10) return 5;
    if (v == 5) return 6;
    if (v == 4) return 7;
    if (v == 2.5) return 8;
    if (v == 2) return 9;
    if (v == 1.25) return 10;
    if (v == 1) return 11;
    return -1;
}
int cbRange(double v) {
    if (v == 20) return 15;
    if (v == 10) return 1;
    if (v == 5) return 0;
    if (v == 4) return 16;
    if (v == 2.5) return 2;
    if (v == 2) return 14;
    if (v == 1.25) return 3;
    if (v == 1) return 4;
    return -1;
}

}  // namespace

bool isSupportedRange(double v) { return ulRange(v) >= 0; }

int Board::nextBoardNum_ = 0;

Library& Library::instance() {
    static Library lib;
    return lib;
}

Library::Library() {
#ifdef Q_OS_WIN
    windows_ = true;
    QLibrary* lib = new QLibrary(QStringLiteral("cbw64"));
    name_ = QStringLiteral("cbw64.dll");
    const char* names[] = {"cbGetDaqDeviceInventory", "cbCreateDaqDevice", nullptr, nullptr, "cbReleaseDaqDevice", "cbVIn",
                           "cbVOut", "cbDConfigPort", "cbDOut", "cbGetErrMsg", "cbIgnoreInstaCal", "cbAInputMode"};
#else
    QLibrary* lib = new QLibrary(QStringLiteral("uldaq"), 1);
    if (!lib->load()) lib->setFileNameAndVersion(QStringLiteral("uldaq"), QString());
    name_ = QStringLiteral("libuldaq");
    const char* names[] = {"ulGetDaqDeviceInventory", "ulCreateDaqDevice", "ulConnectDaqDevice", "ulDisconnectDaqDevice",
                           "ulReleaseDaqDevice", "ulAIn", "ulAOut", "ulDConfigPort", "ulDOut", "ulGetErrMsg", nullptr, nullptr};
#endif
    if (!lib->load()) {
        error_ = QStringLiteral("%1 not found: install the MCC data acquisition software").arg(name_);
        return;
    }
    for (int i = 0; i < 12; ++i) {
        if (!names[i]) continue;
        f_[i] = reinterpret_cast<void*>(lib->resolve(names[i]));
        if (!f_[i]) {
            error_ = QStringLiteral("%1 lacks %2: update the MCC data acquisition software").arg(name_, names[i]);
            return;
        }
    }
    if (windows_) reinterpret_cast<CbIgnore>(f_[Ignore])();  // boards by serial number, not InstaCal's list
    ok_ = true;
}

static QString errText(const Library& lib, void* fn, int code, bool windows) {
    char buf[600] = {};
    if (fn) {
        if (windows) reinterpret_cast<CbErrMsg>(fn)(code, buf);
        else reinterpret_cast<UlErrMsg>(fn)(code, buf);
    }
    Q_UNUSED(lib);
    const QString msg = QString::fromLocal8Bit(buf).trimmed();
    return msg.isEmpty() ? QStringLiteral("MCC error %1").arg(code) : msg;
}

QList<DeviceInfo> Library::devices(QString* err) {
    QList<DeviceInfo> out;
    if (!ok_) {
        if (err) *err = error_;
        return out;
    }
    if (windows_) {
        CbDescriptor d[16];
        std::memset(d, 0, sizeof d);
        int n = 16;
        const int rc = reinterpret_cast<CbInventory>(f_[Inventory])(kUsb, d, &n);
        if (rc) {
            if (err) *err = errText(*this, f_[ErrMsg], rc, true);
            return out;
        }
        for (int i = 0; i < n && i < 16; ++i)
            out.append({QString::fromLatin1(d[i].productName), QString::fromLatin1(d[i].uniqueId), d[i].productId});
    } else {
        UlDescriptor d[16];
        std::memset(d, 0, sizeof d);
        unsigned int n = 16;
        const int rc = reinterpret_cast<UlInventory>(f_[Inventory])(kUsb, d, &n);
        if (rc) {
            if (err) *err = errText(*this, f_[ErrMsg], rc, false);
            return out;
        }
        for (unsigned int i = 0; i < n && i < 16; ++i)
            out.append({QString::fromLatin1(d[i].productName), QString::fromLatin1(d[i].uniqueId), d[i].productId});
    }
    return out;
}

Board::~Board() { close(); }

bool Board::open(const QString& uniqueId, QString* err) {
    close();
    Library& lib = Library::instance();
    if (!lib.ok_) {
        if (err) *err = lib.error_;
        return false;
    }
    if (lib.windows_) {
        CbDescriptor d[16];
        std::memset(d, 0, sizeof d);
        int n = 16;
        int rc = reinterpret_cast<CbInventory>(lib.f_[Inventory])(kUsb, d, &n);
        for (int i = 0; rc == 0 && i < n && i < 16; ++i) {
            if (QString::fromLatin1(d[i].uniqueId).compare(uniqueId, Qt::CaseInsensitive) != 0) continue;
            const int num = nextBoardNum_++;
            rc = reinterpret_cast<CbCreate>(lib.f_[Create])(num, d[i]);
            if (rc) break;
            boardNum_ = num;
            open_ = true;
            id_ = uniqueId;
            return true;
        }
        if (err) *err = rc ? errText(lib, lib.f_[ErrMsg], rc, true) : QStringLiteral("Box %1 not found").arg(uniqueId);
        return false;
    }
    UlDescriptor d[16];
    std::memset(d, 0, sizeof d);
    unsigned int n = 16;
    int rc = reinterpret_cast<UlInventory>(lib.f_[Inventory])(kUsb, d, &n);
    for (unsigned int i = 0; rc == 0 && i < n && i < 16; ++i) {
        if (QString::fromLatin1(d[i].uniqueId).compare(uniqueId, Qt::CaseInsensitive) != 0) continue;
        const long long h = reinterpret_cast<UlCreate>(lib.f_[Create])(d[i]);
        if (!h) break;
        rc = reinterpret_cast<UlHandleFn>(lib.f_[Connect])(h);
        if (rc) {
            reinterpret_cast<UlHandleFn>(lib.f_[Release])(h);
            break;
        }
        handle_ = reinterpret_cast<void*>(h);
        open_ = true;
        id_ = uniqueId;
        return true;
    }
    if (err) *err = rc ? errText(lib, lib.f_[ErrMsg], rc, false) : QStringLiteral("Box %1 not found").arg(uniqueId);
    return false;
}

void Board::close() {
    if (!open_) return;
    Library& lib = Library::instance();
    if (lib.windows_) {
        reinterpret_cast<CbRelease>(lib.f_[Release])(boardNum_);
    } else {
        const long long h = reinterpret_cast<long long>(handle_);
        reinterpret_cast<UlHandleFn>(lib.f_[Disconnect])(h);
        reinterpret_cast<UlHandleFn>(lib.f_[Release])(h);
    }
    open_ = false;
    handle_ = nullptr;
    boardNum_ = -1;
    lastMode_ = -1;
    portOut_[0] = portOut_[1] = false;
}

bool Board::readVolts(int channel, InputMode mode, double rangeVolts, double* volts, QString* err) {
    if (!open_) {
        if (err) *err = QStringLiteral("Box not open");
        return false;
    }
    if (mode == InputMode::SingleEnded) rangeVolts = 10;  // the only single-ended range
    Library& lib = Library::instance();
    if (lib.windows_) {
        const int m = mode == InputMode::Differential ? 0 : 1;
        if (m != lastMode_) {
            const int rc = reinterpret_cast<CbInputMode>(lib.f_[InputModeFn])(boardNum_, m);
            if (rc) {
                if (err) *err = errText(lib, lib.f_[ErrMsg], rc, true);
                return false;
            }
            lastMode_ = m;
        }
        float v = 0;
        const int rc = reinterpret_cast<CbVIn>(lib.f_[AIn])(boardNum_, channel, cbRange(rangeVolts), &v, 0);
        if (rc) {
            if (err) *err = errText(lib, lib.f_[ErrMsg], rc, true);
            return false;
        }
        *volts = v;
        return true;
    }
    const int m = mode == InputMode::Differential ? 1 : 2;
    const int rc = reinterpret_cast<UlAIn>(lib.f_[AIn])(reinterpret_cast<long long>(handle_), channel, m,
                                                        ulRange(rangeVolts), 0, volts);
    if (rc) {
        if (err) *err = errText(lib, lib.f_[ErrMsg], rc, false);
        return false;
    }
    return true;
}

bool Board::writeVolts(int channel, double volts, QString* err) {
    if (!open_) {
        if (err) *err = QStringLiteral("Box not open");
        return false;
    }
    volts = std::clamp(volts, 0.0, 5.0);
    Library& lib = Library::instance();
    const int rc = lib.windows_
        ? reinterpret_cast<CbVOut>(lib.f_[AOut])(boardNum_, channel, 101, float(volts), 0)
        : reinterpret_cast<UlAOut>(lib.f_[AOut])(reinterpret_cast<long long>(handle_), channel, 1006, 0, volts);
    if (rc) {
        if (err) *err = errText(lib, lib.f_[ErrMsg], rc, lib.windows_);
        return false;
    }
    return true;
}

bool Board::writePort(int port, quint8 value, QString* err) {
    if (!open_ || port < 0 || port > 1) {
        if (err) *err = open_ ? QStringLiteral("No digital port %1").arg(port) : QStringLiteral("Box not open");
        return false;
    }
    Library& lib = Library::instance();
    const int type = 10 + port;  // FIRSTPORTA, FIRSTPORTB (same in both libraries)
    int rc = 0;
    if (!portOut_[port]) {
        rc = lib.windows_ ? reinterpret_cast<CbDConfig>(lib.f_[DConfig])(boardNum_, type, 1)  // cbw: 1 = out
                          : reinterpret_cast<UlDConfig>(lib.f_[DConfig])(reinterpret_cast<long long>(handle_), type, 2);
        if (!rc) portOut_[port] = true;
    }
    if (!rc)
        rc = lib.windows_ ? reinterpret_cast<CbDOut>(lib.f_[DOut])(boardNum_, type, value)
                          : reinterpret_cast<UlDOut>(lib.f_[DOut])(reinterpret_cast<long long>(handle_), type, value);
    if (rc) {
        if (err) *err = errText(lib, lib.f_[ErrMsg], rc, lib.windows_);
        return false;
    }
    return true;
}

}  // namespace mcc
