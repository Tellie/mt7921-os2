// tools.h - finds OS/2 command line tools (inetcfg, ifconfig) for QProcess. GPL-2.0.
#pragma once
#include <QString>
#include <QFont>

// Full path of e.g. "inetcfg": PATH (with .exe), then x:\MPTN\BIN and x:\TCPIP\BIN on the boot drive.
QString findTool(const QString &name);

// Courier (fixed pitch) for logs and status text; Qt's FixedFont on OS/2 is often proportional.
QFont monoFont();
