// main.cpp - WiFi Monitor for the mt7921-os2 driver (phase 1 of a new XWLAN). GPL-2.0.
// Options:  -mini       start with only the desktop monitor
//           -lang nl    force a language (default: LANG, e.g. nl_NL)
#include <QApplication>
#include <QTranslator>
#include <QLocale>
#include <QSettings>
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("WiFi Monitor"));
    app.setOrganizationName(QStringLiteral("mt7921-os2"));
    app.setQuitOnLastWindowClosed(false);             // the desktop monitor may stay alone

    bool mini = false;
    QString lang;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); i++) {
        if (args[i] == QLatin1String("-mini") || args[i] == QLatin1String("/mini"))
            mini = true;
        else if ((args[i] == QLatin1String("-lang") || args[i] == QLatin1String("/lang")) && i + 1 < args.size())
            lang = args[++i];
    }
    if (lang.isEmpty())                                 // OS/2: Qt does not always pick up LANG itself
        lang = QString::fromLocal8Bit(qgetenv("LANG")).section(QLatin1Char('_'), 0, 0).toLower();
    if (lang.isEmpty())
        lang = QLocale::system().name().section(QLatin1Char('_'), 0, 0);

    QTranslator tr;                                    // wifimon_nl.qm next to the program
    if (lang != QLatin1String("en") &&
        tr.load(QStringLiteral("wifimon_") + lang, app.applicationDirPath()))
        app.installTranslator(&tr);

    MainWindow w;
    const bool desk = QSettings().value(QStringLiteral("deskmon/visible"), false).toBool();
    if (mini || desk)
        w.showDeskMonitor(true);
    if (!mini)
        w.show();
    return app.exec();
}
