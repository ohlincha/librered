#include "core/datalog.h"

#include <QDateTime>
#include <cmath>

bool DataLog::open(const QString& path, const QStringList& meta, const QStringList& columns, QString* err) {
    close();
    f_.setFileName(path);
    if (!f_.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::NewOnly)) {
        if (err) *err = QStringLiteral("%1: %2").arg(path, f_.errorString());
        return false;
    }
    QByteArray head;
    head += "# LibreRED " LIBRERED_VERSION "\n";
    head += "# started " + QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8() + "\n";
    for (const QString& m : meta) head += "# " + m.toUtf8() + "\n";
    head += "time_s," + columns.join(',').toUtf8() + "\n";
    f_.write(head);
    f_.flush();
    lines_ = 0;
    return true;
}

void DataLog::close() {
    if (f_.isOpen()) f_.close();
}

bool DataLog::append(double t, const QVector<double>& values) {
    if (!f_.isOpen()) return false;
    QByteArray line = QByteArray::number(t, 'f', 3);
    for (double v : values) {
        line += ',';
        if (!std::isnan(v)) line += QByteArray::number(v, 'g', 7);
    }
    line += '\n';
    const bool ok = f_.write(line) == line.size() && f_.flush();
    if (ok) ++lines_;
    return ok;
}
