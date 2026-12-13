#include "core/victor.h"

#include <QDateTime>
#include <cmath>
#include <limits>

#if defined(Q_OS_LINUX)
#include <QDir>
#include <QFile>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#elif defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>
#include <deque>
#endif

namespace victor {

namespace {
constexpr int kLen = 14;
constexpr quint16 kVid = 0x1244, kPid = 0xD237;
const char kKey[] = "jodenxunickxia";
const int kShuffle[kLen] = {6, 13, 5, 11, 2, 7, 9, 8, 3, 10, 12, 0, 4, 1};

quint8 reverseBits(quint8 b) {
    quint8 r = 0;
    for (int i = 0; i < 8; ++i)
        if (b & (1 << i)) r |= quint8(1 << (7 - i));
    return r;
}
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
}  // namespace

QByteArray unscramble(const QByteArray& raw) {
    if (raw.size() != kLen) return {};
    bool any = false;
    for (char c : raw) any |= c != 0;
    if (!any) return {};
    QByteArray out(kLen, 0);
    for (int i = 0; i < kLen; ++i)
        out[kLen - 1 - kShuffle[i]] = char(reverseBits(quint8(quint8(raw[i]) - quint8(kKey[i]))));
    return out;
}

bool decode(const QByteArray& p, Reading* r, QString* err) {
    auto fail = [&](const char* m) {
        if (err) *err = QString::fromLatin1(m);
        return false;
    };
    if (p.size() != kLen) return fail("bad length");
    if ((p[0] != '+' && p[0] != '-') || p[12] != '\r' || p[13] != '\n') return fail("bad framing");
    const int sign = p[0] == '-' ? -1 : 1;
    const QByteArray digits = p.mid(1, 4);
    const bool overload = digits == "?0:?";
    if (!overload)
        for (char c : digits)
            if (c < '0' || c > '9') return fail("bad digits");
    int dp = -1;
    switch (p[6]) {
    case '0': dp = 0; break;
    case '1': dp = 3; break;
    case '2': dp = 2; break;
    case '4': dp = 1; break;
    default: return fail("bad decimal point");
    }
    const quint8 b7 = quint8(p[7]), b8 = quint8(p[8]), b9 = quint8(p[9]), b10 = quint8(p[10]);
    auto bit = [](quint8 b, int i) { return (b & (1 << i)) != 0; };
    r->dc = bit(b7, 4);
    r->ac = bit(b7, 3);
    r->hold = bit(b7, 1);
    const bool nano = bit(b8, 1);
    const bool micro = bit(b9, 7), milli = bit(b9, 6), kilo = bit(b9, 5), mega = bit(b9, 4), diode = bit(b9, 2),
               percent = bit(b9, 1);
    if (int(nano) + int(micro) + int(milli) + int(kilo) + int(mega) > 1) return fail("multiple prefixes");
    int exp = 0;
    QString prefix;
    if (nano) exp = -9, prefix = QStringLiteral("n");
    if (micro) exp = -6, prefix = QStringLiteral("µ");
    if (milli) exp = -3, prefix = QStringLiteral("m");
    if (kilo) exp = 3, prefix = QStringLiteral("k");
    if (mega) exp = 6, prefix = QStringLiteral("M");
    const struct { bool on; const char* unit; } units[] = {
        {bit(b10, 7) || diode, "V"}, {bit(b10, 6), "A"}, {bit(b10, 5), "Ohm"}, {bit(b10, 4), "hFE"},
        {bit(b10, 3), "Hz"}, {bit(b10, 2), "F"}, {bit(b10, 1), "°C"}, {bit(b10, 0), "°F"}, {percent, "%"}};
    r->unit.clear();
    for (const auto& u : units)
        if (u.on) {
            r->unit = QString::fromUtf8(u.unit);
            break;
        }
    QString number;
    if (overload) {
        r->value = sign * std::numeric_limits<double>::infinity();
        number = sign < 0 ? QStringLiteral("-OL") : QStringLiteral("OL");
    } else {
        const int n = digits.toInt();
        number = (sign < 0 ? QStringLiteral("-") : QString()) +
                 (dp ? QString::number(n / std::pow(10.0, dp), 'f', dp) : QString::number(n));
        r->value = sign * n * std::pow(10.0, exp - dp);
    }
    r->display = (number + QLatin1Char(' ') + prefix + r->unit).trimmed();
    return true;
}

// ---- platform back-ends: open a device and read one report with a timeout ----

#if defined(Q_OS_LINUX)
struct Meter::Impl {
    int fd = -1;
    bool open(const QString& path, QString* err) {
        fd = ::open(path.toLocal8Bit().constData(), O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            if (err)
                *err = errno == EACCES ? QStringLiteral("%1: no permission (install the victor-dmm udev rule)").arg(path)
                                       : QStringLiteral("%1: cannot open").arg(path);
            return false;
        }
        return true;
    }
    // >0 bytes, 0 timeout, -1 gone
    int read(char* buf, int len, int timeoutMs) {
        pollfd p{fd, POLLIN, 0};
        const int n = ::poll(&p, 1, timeoutMs);
        if (n <= 0) return 0;
        const ssize_t got = ::read(fd, buf, size_t(len));
        return got > 0 ? int(got) : -1;
    }
    void close() {
        if (fd >= 0) ::close(fd);
        fd = -1;
    }
};

QList<Device> devices() {
    QList<Device> out;
    const QDir base(QStringLiteral("/sys/class/hidraw"));
    for (const QString& name : base.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QFile f(base.filePath(name + QStringLiteral("/device/uevent")));
        if (!f.open(QIODevice::ReadOnly)) continue;
        QString hidName;
        bool match = false;
        for (const QByteArray& line : f.readAll().split('\n')) {
            if (line.startsWith("HID_ID=")) {
                const QList<QByteArray> parts = line.mid(7).split(':');
                match = parts.size() == 3 && parts[1].toUInt(nullptr, 16) == kVid && parts[2].toUInt(nullptr, 16) == kPid;
            }
            if (line.startsWith("HID_NAME=")) hidName = QString::fromUtf8(line.mid(9));
        }
        if (match) out.append({QStringLiteral("/dev/") + name, hidName});
    }
    return out;
}

#elif defined(Q_OS_WIN)
struct Meter::Impl {
    HANDLE h = INVALID_HANDLE_VALUE;
    OVERLAPPED ov{};
    int reportLen = 65;
    QByteArray buf;
    bool open(const QString& path, QString* err) {
        h = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            h = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            if (err) *err = QStringLiteral("Cannot open the multimeter (error %1)").arg(GetLastError());
            return false;
        }
        PHIDP_PREPARSED_DATA pp = nullptr;
        if (HidD_GetPreparsedData(h, &pp)) {
            HIDP_CAPS caps;
            if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS) reportLen = caps.InputReportByteLength;
            HidD_FreePreparsedData(pp);
        }
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        buf.resize(reportLen);
        return true;
    }
    int read(char* out, int len, int timeoutMs) {
        DWORD got = 0;
        ResetEvent(ov.hEvent);
        if (!ReadFile(h, buf.data(), DWORD(buf.size()), &got, &ov)) {
            if (GetLastError() != ERROR_IO_PENDING) return -1;
            if (WaitForSingleObject(ov.hEvent, DWORD(timeoutMs)) != WAIT_OBJECT_0) {
                CancelIo(h);
                GetOverlappedResult(h, &ov, &got, TRUE);
                return 0;
            }
            if (!GetOverlappedResult(h, &ov, &got, FALSE)) return -1;
        }
        if (got <= 1) return 0;
        const int n = std::min(int(got) - 1, len);  // Windows puts the report id first
        memcpy(out, buf.constData() + 1, size_t(n));
        return n;
    }
    void close() {
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        if (ov.hEvent) CloseHandle(ov.hEvent);
        h = INVALID_HANDLE_VALUE;
        ov.hEvent = nullptr;
    }
};

QList<Device> devices() {
    QList<Device> out;
    GUID guid;
    HidD_GetHidGuid(&guid);
    HDEVINFO info = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (info == INVALID_HANDLE_VALUE) return out;
    for (DWORD i = 0;; ++i) {
        SP_DEVICE_INTERFACE_DATA ifd{};
        ifd.cbSize = sizeof ifd;
        if (!SetupDiEnumDeviceInterfaces(info, nullptr, &guid, i, &ifd)) break;
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(info, &ifd, nullptr, 0, &need, nullptr);
        QByteArray mem(int(need) + 4, 0);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(mem.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(info, &ifd, detail, need, nullptr, nullptr)) continue;
        HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                               nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES a{};
        a.Size = sizeof a;
        const bool ok = HidD_GetAttributes(h, &a);
        CloseHandle(h);
        if (ok && a.VendorID == kVid && a.ProductID == kPid)
            out.append({QString::fromWCharArray(detail->DevicePath), QStringLiteral("VICTOR multimeter")});
    }
    SetupDiDestroyDeviceInfoList(info);
    return out;
}

#elif defined(Q_OS_MACOS)
static int intProp(IOHIDDeviceRef d, CFStringRef key) {
    CFTypeRef ref = IOHIDDeviceGetProperty(d, key);
    int v = -1;
    if (ref && CFGetTypeID(ref) == CFNumberGetTypeID()) CFNumberGetValue(CFNumberRef(ref), kCFNumberSInt32Type, &v);
    return v;
}

// all matching devices, retained; the caller releases them
static QList<QPair<QString, IOHIDDeviceRef>> macDevices() {
    QList<QPair<QString, IOHIDDeviceRef>> out;
    IOHIDManagerRef mgr = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
    IOHIDManagerSetDeviceMatching(mgr, nullptr);
    CFSetRef set = IOHIDManagerCopyDevices(mgr);
    if (set) {
        const CFIndex n = CFSetGetCount(set);
        std::vector<const void*> v(static_cast<size_t>(n));
        CFSetGetValues(set, v.data());
        for (const void* p : v) {
            auto d = IOHIDDeviceRef(p);
            if (intProp(d, CFSTR(kIOHIDVendorIDKey)) != kVid || intProp(d, CFSTR(kIOHIDProductIDKey)) != kPid) continue;
            const int loc = intProp(d, CFSTR(kIOHIDLocationIDKey));
            CFRetain(d);
            out.append({QStringLiteral("usb-location-%1").arg(quint32(loc), 8, 16, QChar('0')), d});
        }
        CFRelease(set);
    }
    CFRelease(mgr);
    return out;
}

struct Meter::Impl {
    IOHIDDeviceRef dev = nullptr;
    QString path;
    uint8_t report[64];
    std::deque<QByteArray> q;
    bool scheduled = false;
    static void onReport(void* ctx, IOReturn, void*, IOHIDReportType, uint32_t, uint8_t* data, CFIndex len) {
        static_cast<Impl*>(ctx)->q.emplace_back(reinterpret_cast<const char*>(data), int(len));
    }
    bool open(const QString& p, QString* err) {
        for (auto& [name, d] : macDevices()) {
            if (!dev && (p.isEmpty() || name == p)) {
                dev = d;
                path = name;
            } else {
                CFRelease(d);
            }
        }
        if (!dev) {
            if (err) *err = QStringLiteral("Multimeter not found");
            return false;
        }
        if (IOHIDDeviceOpen(dev, kIOHIDOptionsTypeNone) != kIOReturnSuccess) {
            if (err) *err = QStringLiteral("Cannot open the multimeter (allow Input Monitoring in System Settings)");
            CFRelease(dev);
            dev = nullptr;
            return false;
        }
        return true;
    }
    int read(char* out, int len, int timeoutMs) {
        if (!scheduled) {  // on the reading thread, which runs the run loop
            IOHIDDeviceRegisterInputReportCallback(dev, report, sizeof report, &Impl::onReport, this);
            IOHIDDeviceScheduleWithRunLoop(dev, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
            scheduled = true;
        }
        if (q.empty()) CFRunLoopRunInMode(kCFRunLoopDefaultMode, timeoutMs / 1000.0, true);
        if (q.empty()) return 0;
        const QByteArray r = q.front();
        q.pop_front();
        const int n = std::min(int(r.size()), len);
        memcpy(out, r.constData(), size_t(n));
        return n;
    }
    void close() {
        if (dev) {
            if (scheduled) IOHIDDeviceUnscheduleFromRunLoop(dev, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
            IOHIDDeviceClose(dev, kIOHIDOptionsTypeNone);
            CFRelease(dev);
        }
        dev = nullptr;
        scheduled = false;
    }
};

QList<Device> devices() {
    QList<Device> out;
    for (auto& [name, d] : macDevices()) {
        out.append({name, QStringLiteral("VICTOR multimeter")});
        CFRelease(d);
    }
    return out;
}

#else
struct Meter::Impl {
    bool open(const QString&, QString* err) {
        if (err) *err = QStringLiteral("Multimeters are not supported on this system");
        return false;
    }
    int read(char*, int, int) { return -1; }
    void close() {}
};
QList<Device> devices() { return {}; }
#endif

// ---- the meter: a thread keeps the newest reading ----

Meter::Meter() : d_(std::make_unique<Impl>()) {}
Meter::~Meter() { close(); }

bool Meter::open(const QString& path, QString* err) {
    close();
    QString p = path;
#if !defined(Q_OS_MACOS)
    if (p.isEmpty()) {
        const QList<Device> all = devices();
        if (all.isEmpty()) {
            if (err) *err = QStringLiteral("No multimeter found (VICTOR, USB 1244:d237)");
            return false;
        }
        p = all.first().path;
    }
    if (!d_->open(p, err)) return false;
    path_ = p;
#else
    // IOKit: the device must be opened and scheduled on the thread that reads it
    std::atomic<int> result{0};
    QString e;
    stop_ = false;
    thread_ = std::thread([this, p, &result, &e] {
        if (!d_->open(p, &e)) {
            result = -1;
            return;
        }
        path_ = d_->path;
        result = 1;
        run();
    });
    while (result == 0) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    if (result < 0) {
        thread_.join();
        if (err) *err = e;
        return false;
    }
    running_ = true;
    return true;
#endif
    stop_ = false;
    running_ = true;
    thread_ = std::thread([this] { run(); });
    return true;
}

void Meter::run() {
    char buf[128];
    QByteArray pending;
    while (!stop_) {
        const int n = d_->read(buf, sizeof buf, 300);
        if (n < 0) {
            std::lock_guard<std::mutex> g(m_);
            error_ = QStringLiteral("Multimeter disconnected");
            break;
        }
        if (n == 0) continue;
        pending.append(buf, n);
        while (pending.size() >= kLen) {
            const QByteArray pkt = unscramble(pending.left(kLen));
            pending.remove(0, kLen);
            Reading r;
            if (!pkt.isEmpty() && decode(pkt, &r, nullptr)) {
                std::lock_guard<std::mutex> g(m_);
                last_ = r;
                lastMs_ = nowMs();
                error_.clear();
            }
        }
    }
#if defined(Q_OS_MACOS)
    d_->close();
#endif
    running_ = false;
}

void Meter::close() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
#if !defined(Q_OS_MACOS)
    d_->close();
#endif
    running_ = false;
}

bool Meter::latest(Reading* r, int maxAgeMs, QString* err) const {
    std::lock_guard<std::mutex> g(m_);
    if (lastMs_ == 0 || nowMs() - lastMs_ > maxAgeMs) {
        if (err) *err = error_.isEmpty() ? QStringLiteral("no reading from the multimeter") : error_;
        return false;
    }
    *r = last_;
    return true;
}

}  // namespace victor
