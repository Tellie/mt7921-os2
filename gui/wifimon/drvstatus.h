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
    // for the Adapter / Connection pages (v0.6)
    QString adapter;                // ADAPTER=
    QString pciId, pciSub;          // PCI= ... ID=14C3:7961 SUB=1A3B:4682
    int     irq = 0;
    QString mac;                    // MAC=
    QString fwFile;                 // FWFILE=
    bool    fwLoaded = false;
    bool    ready = false;          // STATE=... READY
    quint32 irqs = 0;               // IRQS=
    quint32 frRx = 0, frTx = 0;     // DATA rx= / tx= (frames)
    quint32 txAcked = 0, txNotAcked = 0;   // TXSUM data ACKed / data NOT ACKed
    quint32 drops = 0;              // DATA drop= (sum)
    int     baSessions = 0;         // BA(rx aggregation) sessions=
    int     txbaAccepted = 0;       // TXBA accepted=
    int     centre = 0;             // WIDTH centre= (centre channel of 40/80 MHz)
    QList<DrvNet> nets;

    static DrvStatus read();        // reads \DEV\WRND32$ and parses it
    static DrvStatus parse(const QString &text);
    static bool command(const QString &cmd);   // "echo <cmd> > \DEV\WRND32$"
};
