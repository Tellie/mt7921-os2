// tools.cpp - finds OS/2 command line tools (inetcfg, ifconfig) for QProcess. GPL-2.0.
#include "tools.h"
#include <QStandardPaths>
#include <QFileInfo>
#include <QHash>

char bootDriveLetter();     // bootdrive.cpp

QString findTool(const QString &name)
{
    static QHash<QString, QString> cache;
    auto it = cache.constFind(name);
    if (it != cache.constEnd())
        return it.value();
    QString exe = name + QStringLiteral(".exe");
    QString p = QStandardPaths::findExecutable(exe);
    if (p.isEmpty())
        p = QStandardPaths::findExecutable(name);
    const QChar d(bootDriveLetter());
    for (const QString &dir : {QStringLiteral("%1:/MPTN/BIN/"), QStringLiteral("%1:/TCPIP/BIN/")}) {
        if (!p.isEmpty())
            break;
        QString c = dir.arg(d) + exe;
        if (QFileInfo::exists(c))
            p = c;
    }
    if (p.isEmpty())
        p = exe;                                    // let QProcess try (and report) it
    cache.insert(name, p);
    return p;
}
