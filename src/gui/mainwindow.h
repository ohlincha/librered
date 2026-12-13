#pragma once
// The window. Centre: the live values (one tile per quantity; the selected one is plotted) and the plot.
// Right: sample, Start / Clear / Stop, then the run and stack settings.
#include <QElapsedTimer>
#include <QMainWindow>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QVector>

#include "core/datalog.h"
#include "core/station.h"

class QComboBox;
class QDoubleSpinBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class Reader;
class XYPlot;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(bool simulate, QWidget* parent = nullptr);
    ~MainWindow() override;
    void startRun();   // also used for screenshots

protected:
    void closeEvent(QCloseEvent* e) override;
    bool eventFilter(QObject* o, QEvent* e) override;

signals:
    void openStation(const StationConfig& cfg, bool simulate);
    void readNow(double t);
    void simulatedLoad(double ohm);

private:
    QWidget* buildCentre();
    QWidget* buildRight();
    void buildMenus();
    void reconnect();                  // (re)opens the station with the current settings
    void onOpened(const QStringList& dKeys, const QStringList& dUnits, const QStringList& missing, const QStringList& absent);
    void onReading(double t, const QVector<double>& v, const QStringList& errors, const QStringList& missing,
                   const QStringList& absent);
    void tick();
    void stopRun();
    void clearView();
    void selectTile(int i);
    void updatePlot();
    void updateState();
    void setVoltageSource(bool dmm);
    void saveStation();
    QString stationPath() const;

    QSettings settings_;
    StationConfig cfg_;
    bool simulate_ = false;
    QThread thread_;
    Reader* reader_ = nullptr;
    QTimer tick_;
    QElapsedTimer clock_;
    bool busy_ = false, running_ = false;
    DataLog log_;
    QDateTime runStart_;

    // quantities: the channels, then the derived ones
    QStringList keys_, labels_, units_;
    QVector<int> order_;               // tile order (indices into keys_)
    QVector<QFrame*> tiles_;
    QVector<QLabel*> tileValues_;
    int plotted_ = -1;
    QStringList absent_;
    // what the plot shows: thinned (every 2nd point dropped) when it grows past a limit, so memory stays bounded
    QVector<double> ht_;
    QVector<QVector<double>> hv_;
    int stride_ = 1, skipped_ = 0;

    QWidget* tileBox_ = nullptr;
    XYPlot* plot_ = nullptr;
    QLabel *simBanner_ = nullptr, *devices_ = nullptr, *status_ = nullptr, *problem_ = nullptr;
    QLineEdit* sample_ = nullptr;
    QPushButton *start_ = nullptr, *clear_ = nullptr, *stop_ = nullptr;
    QDoubleSpinBox *interval_ = nullptr, *area_ = nullptr;
    QSpinBox* pairs_ = nullptr;
    QPushButton *srcBox_ = nullptr, *srcDmm_ = nullptr;
    QWidget* simRow_ = nullptr;
    QComboBox* simLoad_ = nullptr;
    QLabel *folder_ = nullptr, *file_ = nullptr;
    QPushButton* folderBtn_ = nullptr;
    QAction *simAct_ = nullptr, *openStationAct_ = nullptr;
};
