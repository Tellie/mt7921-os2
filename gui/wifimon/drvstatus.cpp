// drvstatus.cpp - MT7921 driver status (\DEV\WRND32$). Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "drvstatus.h"
#include <QRegularExpression>
#include <cstdio>

static const char *DEV = "\\DEV\\WRND32$";

DrvStatus DrvStatus::read()
{
    QByteArray buf;
    FILE *f = std::fopen(DEV, "rb");
    if (f) {
        char b[4096];
        size_t n;
        while ((n = std::fread(b, 1, sizeof(b), f)) > 0 && buf.size() < 256 * 1024)
            buf.append(b, int(n));
        std::fclose(f);
    }
    DrvStatus s = parse(QString::fromLatin1(buf));
    s.ok = f != nullptr && !buf.isEmpty();
    return s;
}

bool DrvStatus::command(const QString &cmd)
{
    FILE *f = std::fopen(DEV, "wb");
    if (!f)
        return false;
    QByteArray b = cmd.toLatin1() + "\r\n";
    bool ok = std::fwrite(b.constData(), 1, size_t(b.size()), f) == size_t(b.size());
    std::fclose(f);
    return ok;
}

static quint32 hexval(const QString &line, const QString &key)
{
    QRegularExpression re(QRegularExpression::escape(key) + QStringLiteral("([0-9A-Fa-f]+)"));
    QRegularExpressionMatch m = re.match(line);
    return m.hasMatch() ? m.captured(1).toUInt(nullptr, 16) : 0;
}

DrvStatus DrvStatus::parse(const QString &text)
{
    DrvStatus s;
    s.text = text;
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("\r?\n")));
    for (const QString &l : lines) {
        if (l.startsWith(QLatin1String("DRIVER="))) {
            s.driver = l.mid(7).trimmed();
        } else if (l.startsWith(QLatin1String("LINK="))) {
            // LINK=JOINED 2C AID=0011 JFAIL=00 RSN PTK AUTHORIZED HE VHT80 NSS=2 SCO=1
            const QStringList w = l.mid(5).split(QLatin1Char(' '), Qt::SkipEmptyParts);
            s.joined = !w.isEmpty() && w[0] == QLatin1String("JOINED");
            if (w.size() > 1)
                s.channel = int(w[1].toUInt(nullptr, 16));
            s.he = w.contains(QLatin1String("HE"));
            s.vht80 = w.contains(QLatin1String("VHT80"));
            s.ht40 = w.contains(QLatin1String("HT40"));
            s.rsn = w.contains(QLatin1String("RSN"));
            s.nss = int(hexval(l, QStringLiteral("NSS=")));
            if (s.nss < 1)
                s.nss = 1;
        } else if (l.startsWith(QLatin1String("WPA3 "))) {
            s.sae = l.contains(QLatin1String(" SAE"));
            s.pmf = l.contains(QLatin1String(" PMF"));
        } else if (l.startsWith(QLatin1String("ADAPTER="))) {
            s.adapter = l.mid(8).trimmed();
        } else if (l.startsWith(QLatin1String("PCI="))) {
            QRegularExpressionMatch m = QRegularExpression(
                QStringLiteral("ID=([0-9A-Fa-f:]+) SUB=([0-9A-Fa-f:]+).*IRQ=([0-9A-Fa-f]+)")).match(l);
            if (m.hasMatch()) {
                s.pciId = m.captured(1);
                s.pciSub = m.captured(2);
                s.irq = int(m.captured(3).toUInt(nullptr, 16));
            }
        } else if (l.startsWith(QLatin1String("FWFILE="))) {
            s.fwFile = l.mid(7).section(QLatin1String(" LEN="), 0, 0).trimmed();
            s.fwLoaded = l.contains(QLatin1String("loaded"));
        } else if (l.startsWith(QLatin1String("STATE="))) {
            s.ready = l.contains(QLatin1String("READY"));
        } else if (l.startsWith(QLatin1String("MAC="))) {
            s.mac = l.mid(4, 17);
        } else if (l.startsWith(QLatin1String("NETS="))) {
            s.irqs = hexval(l, QStringLiteral("IRQS="));
        } else if (l.startsWith(QLatin1String("DATA "))) {
            s.frRx = hexval(l, QStringLiteral("DATA rx="));
            QRegularExpressionMatch m = QRegularExpression(QStringLiteral(" tx=([0-9A-Fa-f]+) txbusy")).match(l);
            if (m.hasMatch())
                s.frTx = m.captured(1).toUInt(nullptr, 16);
            m = QRegularExpression(QStringLiteral("drop=([0-9A-Fa-f,]+)")).match(l);
            if (m.hasMatch())
                for (const QString &d : m.captured(1).split(QLatin1Char(',')))
                    s.drops += d.toUInt(nullptr, 16);
        } else if (l.startsWith(QLatin1String("TXSUM "))) {
            s.txAcked = hexval(l, QStringLiteral("data ACKed="));
            s.txNotAcked = hexval(l, QStringLiteral("data NOT ACKed="));
        } else if (l.startsWith(QLatin1String("BA("))) {
            s.baSessions = int(hexval(l, QStringLiteral("sessions=")));
        } else if (l.startsWith(QLatin1String("TXBA("))) {
            s.txbaAccepted = int(hexval(l, QStringLiteral("accepted=")));
        } else if (l.startsWith(QLatin1String("WIDTH "))) {
            s.centre = int(hexval(l, QStringLiteral("centre=")));
        } else if (l.contains(QLatin1String("LANNUM="))) {
            QRegularExpressionMatch m = QRegularExpression(QStringLiteral("LANNUM=([0-9]+)")).match(l);
            if (m.hasMatch())
                s.lanNum = m.captured(1).toInt();
        } else if (l.startsWith(QLatin1String("BYTES "))) {
            s.rxBytes = hexval(l, QStringLiteral(" rx="));
            s.txBytes = hexval(l, QStringLiteral(" tx="));
            s.haveBytes = true;
        } else if (l.startsWith(QLatin1String("RXRING "))) {
            s.peakKBs = int(hexval(l, QStringLiteral("best-second=")));
        } else if (l.startsWith(QLatin1String("SCAN "))) {
            s.scans = int(hexval(l, QStringLiteral("scans=")));
            s.scanShort = int(hexval(l, QStringLiteral(" short=")));
            s.scanReset = int(hexval(l, QStringLiteral(" reset=")));
        } else if (l.startsWith(QLatin1String("DROP0 "))) {
            QRegularExpressionMatch m = QRegularExpression(QStringLiteral("BSSID=([0-9A-Fa-f:]{17})")).match(l);
            if (m.hasMatch())
                s.bssid = m.captured(1).toLower();
        } else if (l.startsWith(QLatin1String("NET="))) {
            // NET=2C D4 HT Odido-051923
            const QString r = l.mid(4);
            DrvNet n;
            n.channel = int(r.left(2).toUInt(nullptr, 16));
            n.dbm = int(r.mid(3, 2).toUInt(nullptr, 16)) - 256;
            int p = r.indexOf(QLatin1Char(' '), 6);
            n.ssid = p > 0 ? r.mid(p + 1).trimmed() : QString();
            s.nets.append(n);
        }
    }
    return s;
}
