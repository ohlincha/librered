#include "gui/mainwindow.h"

#include <QAction>
#include <QActionGroup>
#include <QSettings>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QVBoxLayout>
#include <cmath>

#include "gui/plot.h"
#include "gui/reader.h"
#include "gui/theme.h"

static constexpr int kMaxPoints = 20000;

static QString niceUnit(const QString& u) {
    if (u == QLatin1String("ohm")) return QStringLiteral("Ω");
    if (u == QLatin1String("W/m2")) return QStringLiteral("W/m²");
    return u;
}

static QString fmt(double v) {
    if (std::isnan(v)) return QStringLiteral("–");
    if (std::isinf(v)) return QStringLiteral("open");
    const double a = std::abs(v);
    const int dec = a >= 1000 ? 0 : a >= 100 ? 1 : a >= 10 ? 2 : a >= 1 ? 3 : 4;
    return QString::number(v, 'f', dec);
}

static QLabel* label(const QString& t, const char* role = nullptr) {
    auto* l = new QLabel(t);
    if (role) l->setProperty("role", role);
    return l;
}

static void repolish(QWidget* w) {
    w->style()->unpolish(w);
    w->style()->polish(w);
}

MainWindow::MainWindow(bool simulate, QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("LibreRED"));
    simulate_ = simulate || settings_.value("simulate", false).toBool();
    if (!QFile::exists(stationPath())) cfg_ = StationConfig::defaults();
    else if (QString e; !StationConfig::load(stationPath(), &cfg_, &e)) cfg_ = StationConfig::defaults();

    qRegisterMetaType<StationConfig>("StationConfig");
    qRegisterMetaType<QVector<double>>("QVector<double>");
    reader_ = new Reader;
    reader_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, reader_, &QObject::deleteLater);
    connect(this, &MainWindow::openStation, reader_, &Reader::open);
    connect(this, &MainWindow::readNow, reader_, &Reader::read);
    connect(this, &MainWindow::simulatedLoad, reader_, &Reader::setSimulatedLoad);
    connect(reader_, &Reader::opened, this, &MainWindow::onOpened);
    connect(reader_, &Reader::reading, this, &MainWindow::onReading);
    thread_.start();

    auto* root = new QWidget;
    root->setObjectName("root");
    auto* h = new QHBoxLayout(root);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    h->addWidget(buildCentre(), 1);
    h->addWidget(buildRight());
    setCentralWidget(root);
    buildMenus();

    status_ = new QLabel;
    problem_ = label({}, "warn");
    statusBar()->addWidget(status_);
    statusBar()->addWidget(problem_, 1);

    connect(&tick_, &QTimer::timeout, this, &MainWindow::tick);
    reconnect();
    resize(1400, 820);
}

MainWindow::~MainWindow() {
    tick_.stop();
    log_.close();
    thread_.quit();
    thread_.wait();
}

QString MainWindow::stationPath() const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("station.json"));
}

void MainWindow::saveStation() {
    QString e;
    cfg_.save(stationPath(), &e);
}

// ---------------------------------------------------------------- layout

QWidget* MainWindow::buildCentre() {
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(20, 14, 20, 10);
    v->setSpacing(12);

    auto* head = new QHBoxLayout;
    auto* title = label(QStringLiteral("LibreRED"), "title");
    head->addWidget(title);
    simBanner_ = new QLabel(QStringLiteral("SIMULATOR"));
    simBanner_->setObjectName("simBanner");
    head->addWidget(simBanner_);
    head->addStretch(1);
    devices_ = label({}, "muted");
    devices_->setTextFormat(Qt::RichText);
    head->addWidget(devices_);
    v->addLayout(head);

    tileBox_ = new QWidget;
    new QGridLayout(tileBox_);
    tileBox_->layout()->setContentsMargins(0, 0, 0, 0);
    static_cast<QGridLayout*>(tileBox_->layout())->setSpacing(10);
    v->addWidget(tileBox_);

    plot_ = new XYPlot;
    plot_->setYFromZero(false);
    plot_->setPlaceholder(QStringLiteral("No readings yet"));
    v->addWidget(plot_, 1);
    return w;
}

QWidget* MainWindow::buildRight() {
    auto* f = new QFrame;
    f->setObjectName("sidePanel");
    f->setProperty("side", "right");
    f->setFixedWidth(330);
    auto* v = new QVBoxLayout(f);
    v->setContentsMargins(18, 16, 18, 16);
    v->setSpacing(10);

    v->addWidget(label(QStringLiteral("Sample"), "section"));
    sample_ = new QLineEdit(settings_.value("sample").toString());
    sample_->setPlaceholderText(QStringLiteral("Sample name"));
    connect(sample_, &QLineEdit::textChanged, this, [this](const QString& t) { settings_.setValue("sample", t); });
    v->addWidget(sample_);

    start_ = new QPushButton(QStringLiteral("Start"));
    start_->setObjectName("measure");
    start_->setMinimumHeight(54);
    connect(start_, &QPushButton::clicked, this, &MainWindow::startRun);
    v->addWidget(start_);
    auto* row = new QHBoxLayout;
    clear_ = new QPushButton(QStringLiteral("Clear"));
    clear_->setMinimumHeight(40);
    connect(clear_, &QPushButton::clicked, this, &MainWindow::clearView);
    stop_ = new QPushButton(QStringLiteral("Stop"));
    stop_->setObjectName("stop");
    stop_->setMinimumHeight(40);
    connect(stop_, &QPushButton::clicked, this, &MainWindow::stopRun);
    row->addWidget(clear_);
    row->addWidget(stop_);
    v->addLayout(row);

    v->addSpacing(8);
    v->addWidget(label(QStringLiteral("Run"), "section"));
    auto* form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignLeft);
    interval_ = new QDoubleSpinBox;
    interval_->setRange(0.5, 3600);
    interval_->setDecimals(1);
    interval_->setSuffix(QStringLiteral(" s"));
    interval_->setValue(cfg_.intervalS);
    connect(interval_, &QDoubleSpinBox::editingFinished, this, [this] {
        if (cfg_.intervalS == interval_->value()) return;
        cfg_.intervalS = interval_->value();
        saveStation();
        tick_.setInterval(int(cfg_.intervalS * 1000));
    });
    form->addRow(QStringLiteral("Interval"), interval_);
    v->addLayout(form);

    v->addSpacing(8);
    v->addWidget(label(QStringLiteral("Stack"), "section"));
    auto* sf = new QFormLayout;
    pairs_ = new QSpinBox;
    pairs_->setRange(1, 500);
    pairs_->setValue(cfg_.cellPairs);
    area_ = new QDoubleSpinBox;
    area_->setRange(0.1, 100000);
    area_->setDecimals(1);
    area_->setSuffix(QStringLiteral(" cm²"));
    area_->setValue(cfg_.membraneAreaCm2);
    auto stackChanged = [this] {
        if (cfg_.cellPairs == pairs_->value() && cfg_.membraneAreaCm2 == area_->value()) return;
        cfg_.cellPairs = pairs_->value();
        cfg_.membraneAreaCm2 = area_->value();
        saveStation();
        reconnect();
    };
    connect(pairs_, &QSpinBox::editingFinished, this, stackChanged);
    connect(area_, &QDoubleSpinBox::editingFinished, this, stackChanged);
    sf->addRow(QStringLiteral("Cell pairs"), pairs_);
    sf->addRow(QStringLiteral("Membrane area"), area_);
    v->addLayout(sf);

    v->addSpacing(4);
    v->addWidget(label(QStringLiteral("Stack voltage from"), "section"));
    auto* seg = new QFrame;
    seg->setObjectName("segment");
    auto* sh = new QHBoxLayout(seg);
    sh->setContentsMargins(4, 4, 4, 4);
    sh->setSpacing(4);
    srcBox_ = new QPushButton(QStringLiteral("Measurement box"));
    srcDmm_ = new QPushButton(QStringLiteral("Multimeter"));
    for (auto* b : {srcBox_, srcDmm_}) {
        b->setProperty("seg", true);
        b->setCheckable(true);
        b->setAutoExclusive(true);
        sh->addWidget(b);
    }
    const int iu = cfg_.indexOf("U");
    (iu >= 0 && cfg_.channels[iu].source == Channel::Source::Dmm ? srcDmm_ : srcBox_)->setChecked(true);
    connect(srcBox_, &QPushButton::clicked, this, [this] { setVoltageSource(false); });
    connect(srcDmm_, &QPushButton::clicked, this, [this] { setVoltageSource(true); });
    v->addWidget(seg);

    simRow_ = new QWidget;
    auto* simForm = new QFormLayout(simRow_);
    simForm->setContentsMargins(0, 8, 0, 0);
    simLoad_ = new QComboBox;
    // the positions of the load dial
    for (double r : {0.0, 2.0, 5.0, 20.0, 80.0}) simLoad_->addItem(QStringLiteral("%1 Ω").arg(r), r);
    simLoad_->addItem(QStringLiteral("∞ (open circuit)"), -1.0);
    simLoad_->setCurrentIndex(simLoad_->count() - 1);
    connect(simLoad_, &QComboBox::currentIndexChanged, this,
            [this] { emit simulatedLoad(simLoad_->currentData().toDouble()); });
    simForm->addRow(QStringLiteral("Simulated load"), simLoad_);
    v->addWidget(simRow_);

    v->addStretch(1);
    v->addWidget(label(QStringLiteral("Folder"), "section"));
    QString dir = settings_.value("folder").toString();
    if (dir.isEmpty())
        dir = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(QStringLiteral("LibreRED"));
    settings_.setValue("folder", dir);
    auto* fr = new QHBoxLayout;
    folder_ = label(QDir::toNativeSeparators(dir), "muted");
    folder_->setWordWrap(true);
    folderBtn_ = new QPushButton(QStringLiteral("Change…"));
    folderBtn_->setProperty("ghost", true);
    connect(folderBtn_, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("Folder"),
                                                            settings_.value("folder").toString());
        if (d.isEmpty()) return;
        settings_.setValue("folder", d);
        folder_->setText(QDir::toNativeSeparators(d));
    });
    fr->addWidget(folder_, 1);
    fr->addWidget(folderBtn_);
    v->addLayout(fr);
    file_ = label({}, "muted");
    file_->setWordWrap(true);
    file_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(file_);
    return f;
}

void MainWindow::buildMenus() {
    QMenu* file = menuBar()->addMenu(QStringLiteral("&File"));
    openStationAct_ = file->addAction(QStringLiteral("Open station file…"), this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, QStringLiteral("Station file"), {},
                                                       QStringLiteral("Station (*.json)"));
        if (p.isEmpty()) return;
        StationConfig c;
        QString e;
        if (!StationConfig::load(p, &c, &e)) {
            QMessageBox::warning(this, QStringLiteral("Station file"), e);
            return;
        }
        cfg_ = c;
        saveStation();
        interval_->setValue(cfg_.intervalS);
        pairs_->setValue(cfg_.cellPairs);
        area_->setValue(cfg_.membraneAreaCm2);
        const int iu = cfg_.indexOf("U");
        (iu >= 0 && cfg_.channels[iu].source == Channel::Source::Dmm ? srcDmm_ : srcBox_)->setChecked(true);
        reconnect();
    });
    file->addAction(QStringLiteral("Save station file as…"), this, [this] {
        const QString p = QFileDialog::getSaveFileName(this, QStringLiteral("Station file"), QStringLiteral("station.json"),
                                                       QStringLiteral("Station (*.json)"));
        QString e;
        if (!p.isEmpty() && !cfg_.save(p, &e)) QMessageBox::warning(this, QStringLiteral("Station file"), e);
    });
    file->addSeparator();
    file->addAction(QStringLiteral("Quit"), QKeySequence::Quit, this, &QWidget::close);

    QMenu* inst = menuBar()->addMenu(QStringLiteral("&Instrument"));
    simAct_ = inst->addAction(QStringLiteral("Simulator"));
    simAct_->setCheckable(true);
    simAct_->setChecked(simulate_);
    connect(simAct_, &QAction::toggled, this, [this](bool on) {
        simulate_ = on;
        settings_.setValue("simulate", on);
        reconnect();
    });

    QMenu* settings = menuBar()->addMenu(QStringLiteral("&Settings"));
    QMenu* look = settings->addMenu(QStringLiteral("&Appearance"));
    auto* looks = new QActionGroup(look);
    const QString cur = QSettings().value(QStringLiteral("gui/theme"), QStringLiteral("dark")).toString();
    for (const auto& [id, text] : {std::pair<QString, QString>{"light", "&Light"}, {"dark", "&Dark"}, {"system", "Follow the &desktop"}}) {
        QAction* a = look->addAction(text, this, [this, id = id] {
            QSettings().setValue(QStringLiteral("gui/theme"), id);
            Theme::apply(qobject_cast<QApplication*>(QCoreApplication::instance()), id);
            for (QWidget* w : QApplication::allWidgets()) w->update();
        });
        a->setCheckable(true);
        a->setChecked(id == cur);
        looks->addAction(a);
    }

    QMenu* help = menuBar()->addMenu(QStringLiteral("&Help"));
    help->addAction(QStringLiteral("About LibreRED"), this, [this] {
        QMessageBox::about(this, QStringLiteral("About LibreRED"),
                           QStringLiteral("<b>LibreRED %1</b><br>Reverse electrodialysis and electrodialysis benches."
                                          "<br><br>C. André Ohlin, Umeå University<br>MIT licence"
                                          "<br><br>Tested with: simulator only")
                               .arg(QStringLiteral(LIBRERED_VERSION)));
    });
}

// ---------------------------------------------------------------- station

void MainWindow::reconnect() {
    tick_.stop();
    busy_ = true;   // no reading until the station is open
    emit openStation(cfg_, simulate_);
    if (simulate_) emit simulatedLoad(simLoad_->currentData().toDouble());
    updateState();
}

void MainWindow::setVoltageSource(bool dmm) {
    const int iu = cfg_.indexOf("U");
    if (iu < 0) return;
    Channel& u = cfg_.channels[iu];
    if (dmm == (u.source == Channel::Source::Dmm)) return;
    if (dmm) {
        u.source = Channel::Source::Dmm;
        u.meterUnit = QStringLiteral("V");
        u.kind = QStringLiteral("linear");
        u.gain = 1000;   // mV
        u.offset = 0;
    } else {
        const StationConfig d = StationConfig::defaults();
        const int j = d.indexOf("U");
        if (j >= 0) u = d.channels[j];
        else u.source = Channel::Source::Mcc;
    }
    saveStation();
    reconnect();
}

void MainWindow::onOpened(const QStringList& dKeys, const QStringList& dUnits, const QStringList& missing,
                          const QStringList& absent) {
    absent_ = absent;
    QStringList keys, labels, units;
    for (const Channel& c : cfg_.channels) {
        keys << c.key;
        labels << c.label;
        units << niceUnit(c.unit);
    }
    static const QMap<QString, QString> dLabels{{"I_load", "Current"}, {"P", "Power"}, {"P_density", "Power density"}};
    for (int k = 0; k < dKeys.size(); ++k) {
        keys << dKeys[k];
        labels << dLabels.value(dKeys[k], dKeys[k]);
        units << niceUnit(dUnits.value(k));
    }
    const bool same = keys == keys_;
    keys_ = keys;
    labels_ = labels;
    units_ = units;
    if (!same) {
        // tiles: stack output first, then the solutions, then the reference electrodes, then anything else
        order_.clear();
        for (const char* k : {"U", "I_load", "P", "P_density", "Rload", "kappa_1", "kappa_2", "T_1", "T_2", "Ref1", "Ref2"})
            if (const int i = keys_.indexOf(QLatin1String(k)); i >= 0) order_ << i;
        for (int i = 0; i < keys_.size(); ++i)
            if (!order_.contains(i)) order_ << i;
        auto* g = static_cast<QGridLayout*>(tileBox_->layout());
        qDeleteAll(tiles_);
        tiles_.clear();
        tileValues_.clear();
        tiles_.resize(keys_.size());
        tileValues_.resize(keys_.size());
        const int cols = 6;
        for (int n = 0; n < order_.size(); ++n) {
            const int i = order_[n];
            auto* t = new QFrame;
            t->setObjectName("unitCard");
            t->setCursor(Qt::PointingHandCursor);
            t->installEventFilter(this);
            auto* tv = new QVBoxLayout(t);
            tv->setContentsMargins(12, 8, 12, 8);
            tv->setSpacing(2);
            auto* name = label(labels_[i], "muted");
            auto* val = new QLabel(QStringLiteral("–"));
            val->setFont(Theme::mono(20, QFont::DemiBold));
            auto* unit = label(units_[i], "muted");
            auto* vr = new QHBoxLayout;
            vr->setSpacing(6);
            vr->addWidget(val);
            vr->addWidget(unit, 0, Qt::AlignBottom);
            vr->addStretch(1);
            tv->addWidget(name);
            tv->addLayout(vr);
            g->addWidget(t, n / cols, n % cols);
            tiles_[i] = t;
            tileValues_[i] = val;
        }
        for (int c = 0; c < cols; ++c) g->setColumnStretch(c, 1);
        ht_.clear();
        hv_.clear();
        stride_ = 1;
        selectTile(keys_.indexOf(settings_.value("plotted", "U").toString()));
    }
    problem_->setText(missing.join(QStringLiteral(" · ")));
    clock_.start();
    busy_ = false;
    tick_.start(int(cfg_.intervalS * 1000));
    tick();
    updateState();
}

void MainWindow::tick() {
    if (busy_) return;
    busy_ = true;
    emit readNow(clock_.elapsed() / 1000.0);
}

void MainWindow::onReading(double t, const QVector<double>& v, const QStringList& errors, const QStringList& missing,
                           const QStringList& absent) {
    busy_ = false;
    absent_ = absent;
    if (v.size() != keys_.size()) return;   // a reading from before the station was reopened
    for (int i = 0; i < v.size(); ++i)
        if (tileValues_.value(i)) tileValues_[i]->setText(fmt(v[i]));
    problem_->setText(!missing.isEmpty() ? missing.join(QStringLiteral(" · ")) : errors.value(0));
    if (running_) {
        if (!log_.append(t, v)) {
            const QString f = log_.path();
            stopRun();
            QMessageBox::critical(this, QStringLiteral("Run stopped"),
                                  QStringLiteral("Could not write to %1.").arg(QDir::toNativeSeparators(f)));
            return;
        }
    }
    if (++skipped_ >= stride_) {
        skipped_ = 0;
        ht_ << t;
        hv_ << v;
        if (ht_.size() > kMaxPoints) {
            QVector<double> t2;
            QVector<QVector<double>> v2;
            for (int i = 0; i < ht_.size(); i += 2) {
                t2 << ht_[i];
                v2 << hv_[i];
            }
            ht_ = t2;
            hv_ = v2;
            stride_ *= 2;
        }
    }
    updatePlot();
    updateState();
}

// ---------------------------------------------------------------- run

void MainWindow::startRun() {
    if (running_) return;
    const QString dir = settings_.value("folder").toString();
    QDir().mkpath(dir);
    QString name = sample_->text().trimmed();
    name.replace(QRegularExpression(QStringLiteral("[^\\w.-]+")), QStringLiteral("_"));
    if (name.isEmpty()) name = QStringLiteral("run");
    runStart_ = QDateTime::currentDateTime();
    const QString path =
        QDir(dir).filePath(QStringLiteral("%1_%2.csv").arg(name, runStart_.toString(QStringLiteral("yyyyMMdd-HHmmss"))));
    QStringList cols;
    for (int i = 0; i < keys_.size(); ++i) {
        const int nc = cfg_.channels.size();
        const QString unit = i < nc ? cfg_.channels[i].unit : units_[i];
        cols << QStringLiteral("%1_%2").arg(keys_[i], QString(unit).replace(QStringLiteral("²"), QStringLiteral("2")));
    }
    const int iu = cfg_.indexOf("U");
    QStringList meta{QStringLiteral("sample %1").arg(sample_->text().trimmed()),
                     QStringLiteral("cell pairs %1").arg(cfg_.cellPairs),
                     QStringLiteral("membrane area %1 cm2").arg(cfg_.membraneAreaCm2),
                     QStringLiteral("interval %1 s").arg(cfg_.intervalS),
                     QStringLiteral("stack voltage from %1")
                         .arg(iu >= 0 && cfg_.channels[iu].source == Channel::Source::Dmm ? "multimeter" : "measurement box")};
    if (simulate_) meta << QStringLiteral("simulated");
    QString e;
    if (!log_.open(path, meta, cols, &e)) {
        QMessageBox::critical(this, QStringLiteral("Start"), e);
        return;
    }
    running_ = true;
    file_->setText(QDir::toNativeSeparators(path));
    ht_.clear();
    hv_.clear();
    stride_ = 1;
    skipped_ = 0;
    clock_.start();
    tick_.start(int(cfg_.intervalS * 1000));
    if (!busy_) tick();
    updatePlot();
    updateState();
}

void MainWindow::stopRun() {
    if (!running_) return;
    running_ = false;
    log_.close();
    updateState();
}

void MainWindow::clearView() {
    ht_.clear();
    hv_.clear();
    stride_ = 1;
    skipped_ = 0;
    clock_.start();
    updatePlot();
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (running_ && QMessageBox::question(this, QStringLiteral("Quit"), QStringLiteral("Stop the run and quit?")) !=
                        QMessageBox::Yes) {
        e->ignore();
        return;
    }
    stopRun();
    e->accept();
}

// ---------------------------------------------------------------- view

bool MainWindow::eventFilter(QObject* o, QEvent* e) {
    if (e->type() == QEvent::MouseButtonRelease) {
        const int i = tiles_.indexOf(static_cast<QFrame*>(o));
        if (i >= 0) {
            selectTile(i);
            return true;
        }
    }
    return QMainWindow::eventFilter(o, e);
}

void MainWindow::selectTile(int i) {
    if (i < 0 || i >= keys_.size()) i = order_.value(0, 0);
    plotted_ = i;
    settings_.setValue("plotted", keys_.value(i));
    for (int k = 0; k < tiles_.size(); ++k) {
        if (!tiles_[k]) continue;
        tiles_[k]->setProperty("selected", k == i);
        repolish(tiles_[k]);
    }
    updatePlot();
}

void MainWindow::updatePlot() {
    if (plotted_ < 0 || plotted_ >= keys_.size()) return;
    const bool hours = !ht_.isEmpty() && ht_.last() > 3 * 3600;
    const double scale = hours ? 3600 : 60;
    XYPlot::Series s;
    s.color = Theme::current().series(0);
    s.markers = ht_.size() < 200;
    for (int n = 0; n < ht_.size(); ++n) {
        const double y = hv_[n].value(plotted_);
        if (std::isfinite(y)) s.pts << QPointF(ht_[n] / scale, y);
    }
    const QString unit = units_[plotted_];
    plot_->setLabels(hours ? QStringLiteral("Time (h)") : QStringLiteral("Time (min)"),
                     unit.isEmpty() ? labels_[plotted_] : QStringLiteral("%1 (%2)").arg(labels_[plotted_], unit));
    plot_->setPlaceholder(ht_.isEmpty() ? QStringLiteral("No readings yet") : QStringLiteral("No values"));
    if (s.pts.isEmpty()) plot_->clear();
    else plot_->setSeries({s});
}

void MainWindow::updateState() {
    simBanner_->setVisible(simulate_);
    simRow_->setVisible(simulate_);
    start_->setEnabled(!running_ && !keys_.isEmpty());
    stop_->setEnabled(running_);
    clear_->setEnabled(!running_);
    sample_->setReadOnly(running_);
    for (QWidget* w : std::initializer_list<QWidget*>{interval_, pairs_, area_, srcBox_, srcDmm_, folderBtn_})
        w->setEnabled(!running_);
    simAct_->setEnabled(!running_);
    openStationAct_->setEnabled(!running_);

    // which boxes are there
    QStringList dev;
    if (simulate_) {
        dev << QStringLiteral("Simulated stack");
    } else {
        QStringList seen;
        for (const Channel& c : cfg_.channels) {
            QString name, id;
            switch (c.source) {
            case Channel::Source::Mcc: name = QStringLiteral("Box %1").arg(c.box), id = c.box; break;
            case Channel::Source::Dmm: name = QStringLiteral("Multimeter"), id = QStringLiteral("dmm"); break;
            case Channel::Source::Modbus: name = QStringLiteral("Conductivity meters"), id = QStringLiteral("modbus"); break;
            case Channel::Source::Psu: name = QStringLiteral("Power supply"), id = QStringLiteral("psu"); break;
            }
            if (seen.contains(name)) continue;
            seen << name;
            const bool ok = !absent_.contains(id);
            dev << QStringLiteral("<span style='color:%1'>●</span> %2")
                       .arg((ok ? Theme::current().green : QColor("#d9534f")).name(), name);
        }
    }
    devices_->setText(dev.join(QStringLiteral("&nbsp;&nbsp;&nbsp;")));

    if (running_) {
        const qint64 s = runStart_.secsTo(QDateTime::currentDateTime());
        status_->setText(QStringLiteral("Recording  %1:%2:%3  ·  %4 readings")
                             .arg(s / 3600, 2, 10, QChar('0'))
                             .arg(s / 60 % 60, 2, 10, QChar('0'))
                             .arg(s % 60, 2, 10, QChar('0'))
                             .arg(log_.lines()));
    } else {
        status_->setText(keys_.isEmpty() ? QStringLiteral("Connecting") : QStringLiteral("Monitoring"));
    }
}
