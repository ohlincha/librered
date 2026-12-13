#pragma once
// The measurement file: CSV, one line per reading, written and flushed as each reading comes in, so nothing piles
// up in memory however long a run lasts. Header lines start with '#'.
#include <QFile>
#include <QString>
#include <QStringList>
#include <QVector>

class DataLog {
public:
    bool open(const QString& path, const QStringList& meta, const QStringList& columns, QString* err);
    void close();
    bool isOpen() const { return f_.isOpen(); }
    // t in seconds since the start; NaN values are written as empty fields
    bool append(double t, const QVector<double>& values);
    QString path() const { return f_.fileName(); }
    qint64 lines() const { return lines_; }

private:
    QFile f_;
    qint64 lines_ = 0;
};
