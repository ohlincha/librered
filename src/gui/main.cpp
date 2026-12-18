// LibreRED: the graphical program.
//   LibreRED [--simulate] [--theme dark|light|system]
// Environment: LIBRERED_SHOT=file.png[,seconds[,WxH[,running]]] saves a picture of the window and quits
// (tests, documentation); "running" starts a run first.
#include <QSettings>
#include <QApplication>
#include <QCommandLineParser>
#include <QScreen>
#include <QStyleFactory>
#include <QTimer>

#include "gui/mainwindow.h"
#include "gui/theme.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("LibreRED");
    QApplication::setOrganizationName("LibreRED");
    QApplication::setApplicationVersion(LIBRERED_VERSION);
    QCommandLineParser cl;
    cl.setApplicationDescription("Reverse electrodialysis bench. C. André Ohlin, Umeå University");
    cl.addHelpOption();
    cl.addVersionOption();
    QCommandLineOption simulate("simulate", "Start with the simulator.");
    QCommandLineOption theme("theme", "dark, light or system (default: as chosen in Settings → Appearance).", "name");
    cl.addOption(simulate);
    cl.addOption(theme);
    cl.process(app);

    QApplication::setStyle(QStyleFactory::create("Fusion"));
    Theme::apply(&app, cl.isSet(theme) ? cl.value(theme) : QSettings().value("gui/theme", "dark").toString());
    MainWindow w(cl.isSet(simulate));

    const QStringList shot = qEnvironmentVariable("LIBRERED_SHOT").split(',', Qt::SkipEmptyParts);
    if (!shot.isEmpty()) {
        const QStringList wh = shot.value(2, "1536x864").split('x');
        w.resize(wh.value(0).toInt(), wh.value(1).toInt());
        if (shot.value(3) == QLatin1String("running")) QTimer::singleShot(300, &w, [&w] { w.startRun(); });
        QTimer::singleShot(int(shot.value(1, "3").toDouble() * 1000), &w, [&w, shot] {
            w.grab().save(shot[0]);
            QApplication::exit(0);
        });
    }
    w.show();
    return app.exec();
}
