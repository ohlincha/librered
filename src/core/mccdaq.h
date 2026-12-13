#pragma once
// MCC (Measurement Computing) USB data acquisition, e.g. the USB-1208FS-Plus inside the measurement boxes.
// The vendor library is loaded at run time, so nothing MCC is needed to build:
//   Windows: cbw64.dll (MCC Universal Library, installed with "MCC DAQ Software"/InstaCal)
//   Linux, macOS: libuldaq (the open-source uldaq library from MCC, github.com/mccdaq/uldaq)
// Boards are opened by their serial number (unique id), so USB port order and InstaCal board numbers don't matter.
#include <QList>
#include <QString>

namespace mcc {

struct DeviceInfo {
    QString product;   // e.g. "USB-1208FS-Plus"
    QString uniqueId;  // serial number printed on the board, e.g. "02068B66"
    quint32 productId = 0;
};

enum class InputMode { Differential, SingleEnded };

// The analogue input ranges (bipolar, volts) the USB-1208FS-Plus offers; single-ended inputs only take ±10 V.
bool isSupportedRange(double volts);

class Library {
public:
    static Library& instance();
    bool available() const { return ok_; }
    QString error() const { return error_; }  // why it could not be loaded
    QString name() const { return name_; }
    QList<DeviceInfo> devices(QString* err);

private:
    Library();
    friend class Board;
    bool ok_ = false;
    bool windows_ = false;
    QString name_, error_;
    void* f_[16] = {};
};

class Board {
public:
    Board() = default;
    ~Board();
    Board(const Board&) = delete;
    Board& operator=(const Board&) = delete;

    bool open(const QString& uniqueId, QString* err);
    void close();
    bool isOpen() const { return open_; }
    QString uniqueId() const { return id_; }

    // one reading of an analogue input, in volts
    bool readVolts(int channel, InputMode mode, double rangeVolts, double* volts, QString* err);
    // analogue output 0-5 V
    bool writeVolts(int channel, double volts, QString* err);
    // digital port A (0) or B (1), all eight lines as outputs
    bool writePort(int port, quint8 value, QString* err);

private:
    bool open_ = false;
    QString id_;
    void* handle_ = nullptr;  // uldaq handle
    int boardNum_ = -1;       // cbw board number (assigned here, not from InstaCal)
    int lastMode_ = -1;       // cbw: the input mode set on the board
    bool portOut_[2] = {false, false};
    static int nextBoardNum_;
};

}  // namespace mcc
