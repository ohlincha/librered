#include "gui/reader.h"

void Reader::open(const StationConfig& cfg, bool simulate) {
    QString e;
    const double load = station_.simulated() ? station_.simulator().rLoad : 1e12;
    station_.connect(cfg, simulate, &e);
    station_.simulator().rLoad = load;
    emit opened(station_.derivedKeys(), station_.derivedUnits(), station_.missing(), station_.missingNames());
}

void Reader::read(double t) {
    if (!station_.isConnected()) return;
    QStringList errors;
    QVector<double> v = station_.read(t, &errors);
    v += station_.derive(v);
    emit reading(t, v, errors, station_.missing(), station_.missingNames());
}

void Reader::setSimulatedLoad(double ohm) { station_.simulator().rLoad = ohm < 0 ? 1e12 : ohm; }

void Reader::close() { station_.disconnect(); }
