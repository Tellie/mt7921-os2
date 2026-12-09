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
    QStringList dirs = {QStringLiteral("%1:/MPTN/BIN/").arg(d), QStringLiteral("%1:/TCPIP/BIN/").arg(d)};
    QString ur = QString::fromLocal8Bit(qgetenv("UNIXROOT"));
    if (ur.isEmpty())
        ur = QStringLiteral("%1:").arg(d);
    dirs << ur + QStringLiteral("/usr/sbin/") << ur + QStringLiteral("/usr/bin/") << ur + QStringLiteral("/sbin/");
    for (const QString &dir : dirs) {
        if (!p.isEmpty())
            break;
        QString c = dir + exe;
        if (QFileInfo::exists(c))
            p = c;
    }
    if (p.isEmpty())
        p = exe;                                    // let QProcess try (and report) it
    cache.insert(name, p);
    return p;
}

QFont monoFont()
{
    QFont f(QStringLiteral("Courier"));
    f.setStyleHint(QFont::TypeWriter);
    f.setFixedPitch(true);
    f.setPointSize(10);
    return f;
}
