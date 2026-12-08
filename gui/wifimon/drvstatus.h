// drvstatus.h - reads and parses the MT7921 driver status (\DEV\WRND32$, the same text as
// "copy \DEV\WRND32$ con"). Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#pragma once
#include <QString>
#include <QStringList>
#include <QList>

struct DrvNet {
    int     channel = 0;
    int     dbm = 0;                // signal in dBm
    QString ssid;
};

struct DrvStatus {
    bool    ok = false;             // the device could be read
    QString text;                   // the whole status
    QString driver;                 // "MT7921 0.57 ..."
    bool    joined = false;
    int     channel = 0;
    bool    he = false, vht80 = false, ht40 = false;
    int     nss = 1;
    bool    sae = false, pmf = false, rsn = false;
    QString bssid;                  // from the DROP0 line (the AP we are joined to)
    quint32 rxBytes = 0, txBytes = 0;
    bool    haveBytes = false;      // driver 0.57+
    int     peakKBs = 0;            // best second of the RX ring (KB/s)
    int     scans = 0, scanShort = 0, scanReset = 0;
    int     lanNum = -1;            // LANNUM= (lan1 = 1), for ifconfig
    QList<DrvNet> nets;

    static DrvStatus read();        // reads \DEV\WRND32$ and parses it
    static DrvStatus parse(const QString &text);
    static bool command(const QString &cmd);   // "echo <cmd> > \DEV\WRND32$"
};
