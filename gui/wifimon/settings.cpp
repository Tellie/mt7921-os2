// settings.cpp - WiFi Monitor settings. Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "settings.h"
#include "tools.h"
#include <QSettings>
#include <QCoreApplication>
#include <QFileInfo>
#include <QStandardPaths>
#include <QDir>

char bootDriveLetter();     // bootdrive.cpp

AppSettings AppSettings::load()
{
    QSettings s;
    AppSettings a;
    s.beginGroup(QStringLiteral("manage"));
    a.manage = s.value(QStringLiteral("enabled"), false).toBool();
    a.autoStart = s.value(QStringLiteral("autostart"), true).toBool();
    a.dhcp = s.value(QStringLiteral("dhcp"), true).toBool();
    a.supplicant = s.value(QStringLiteral("supplicant")).toString();
    a.config = s.value(QStringLiteral("config")).toString();
    a.iface = s.value(QStringLiteral("iface")).toString();
    a.dhcpCmd = s.value(QStringLiteral("dhcpcmd"), QStringLiteral("dhclient %i")).toString();
    a.extraArgs = s.value(QStringLiteral("extra")).toString();
    a.suppWindow = s.value(QStringLiteral("window"), 1).toInt();
    s.endGroup();
    if (a.supplicant.isEmpty())
        a.supplicant = guessSupplicant();
    if (a.config.isEmpty())
        a.config = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + QStringLiteral("/wifimon.conf"));
    return a;
}

void AppSettings::save() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("manage"));
    s.setValue(QStringLiteral("enabled"), manage);
    s.setValue(QStringLiteral("autostart"), autoStart);
    s.setValue(QStringLiteral("dhcp"), dhcp);
    s.setValue(QStringLiteral("supplicant"), supplicant);
    s.setValue(QStringLiteral("config"), config);
    s.setValue(QStringLiteral("iface"), iface);
    s.setValue(QStringLiteral("dhcpcmd"), dhcpCmd);
    s.setValue(QStringLiteral("extra"), extraArgs);
    s.setValue(QStringLiteral("window"), suppWindow);
    s.endGroup();
}

QString AppSettings::guessSupplicant()
{
    const QChar d(bootDriveLetter());
    const QStringList dirs = {
        QStringLiteral("%1:/sys/apps/xwps/plugins/xcenter/xwlan"),
        QStringLiteral("%1:/util/xworkplace/plugins/xcenter/xwlan"),
        QStringLiteral("%1:/programs/xworkplace/plugins/xcenter/xwlan"),
    };
    for (const QString &dir : dirs) {
        QString f = dir.arg(d) + QStringLiteral("/wpa_supplicant.exe");
        if (QFileInfo::exists(f))
            return QDir::toNativeSeparators(f);
    }
    QString p = QStandardPaths::findExecutable(QStringLiteral("wpa_supplicant.exe"));
    return p.isEmpty() ? QStringLiteral("wpa_supplicant.exe") : QDir::toNativeSeparators(p);
}
