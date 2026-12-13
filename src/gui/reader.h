#pragma once
// The station on its own thread: readings can take seconds (conductivity range switching, a slow meter), so the
// window never waits for the instrument.
#include <QObject>
#include <QStringList>
#include <QVector>

#include "core/station.h"

class Reader : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

public slots:
    void open(const StationConfig& cfg, bool simulate);
    void read(double t);                   // t: s since the start of the run (or of monitoring)
    void setSimulatedLoad(double ohm);     // simulator only; negative: open circuit
    void close();

signals:
    // missing: what could not be opened, as text; absent: the same by name (box serial, modbus, psu, dmm)
    void opened(const QStringList& derivedKeys, const QStringList& derivedUnits, const QStringList& missing,
                const QStringList& absent);
    // values: the channels, then the derived quantities; NaN where a channel could not be read
    void reading(double t, const QVector<double>& values, const QStringList& errors, const QStringList& missing,
                 const QStringList& absent);

private:
    Station station_;
};
