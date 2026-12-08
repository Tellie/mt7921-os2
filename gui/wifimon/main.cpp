// main.cpp - WiFi Monitor for the mt7921-os2 driver (phase 1 of a new XWLAN). GPL-2.0.
#include <QApplication>
#include <QTranslator>
#include <QLocale>
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("WiFi Monitor"));
    app.setOrganizationName(QStringLiteral("mt7921-os2"));

    QTranslator tr;                                    // wifimon_nl.qm next to the program
    if (tr.load(QLocale(), QStringLiteral("wifimon"), QStringLiteral("_"), app.applicationDirPath()))
        app.installTranslator(&tr);

    MainWindow w;
    w.show();
    return app.exec();
}
