#pragma once
// Modbus RTU master over a serial port (RS-485 adapter), for the conductivity/temperature transmitters.
// Blocking calls: use from the station's worker thread.
#include <QByteArray>
#include <QString>
#include <QVector>
#include <memory>

class QSerialPort;

namespace modbus {

quint16 crc16(const QByteArray& frame);
// a request frame with its CRC appended
QByteArray request(quint8 slave, quint8 function, quint16 address, quint16 count);
// checks a reply (slave, function, byte count, CRC, exception) and returns its registers
bool parseRegisters(const QByteArray& reply, quint8 slave, quint8 function, quint16 count, QVector<quint16>* regs,
                    QString* err);
// a 32-bit float from two registers; highWordFirst: the first register holds the high half
float toFloat(quint16 a, quint16 b, bool highWordFirst);

class Master {
public:
    Master();
    ~Master();
    bool open(const QString& port, int baud, char parity, int stopBits, QString* err);  // parity 'N', 'E', 'O'
    void close();
    bool isOpen() const;
    // function 3 (holding) or 4 (input registers)
    bool read(quint8 slave, quint8 function, quint16 address, quint16 count, QVector<quint16>* regs, QString* err);
    int timeoutMs = 500;
    int retries = 2;

private:
    std::unique_ptr<QSerialPort> port_;
    int baud_ = 19200;
};

}  // namespace modbus
