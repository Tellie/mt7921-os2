// wpactrl.cpp - wpa_supplicant control interface over UDP
// Protocol (wpa_supplicant ctrl_iface_udp.c): send "GET_COOKIE", get "COOKIE=<hex>", then prefix every
// command with "COOKIE=<hex> ". Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "wpactrl.h"
#include <QUdpSocket>
#include <QNetworkDatagram>
#include <QHostAddress>
#include <QElapsedTimer>
#include <QDateTime>

WpaCtrl::WpaCtrl(QObject *parent, quint16 port)
    : QObject(parent), m_cmd(new QUdpSocket(this)), m_mon(new QUdpSocket(this)), m_port(port)
{
    m_cmd->bind(QHostAddress::LocalHost, 0);
    m_mon->bind(QHostAddress::LocalHost, 0);
    connect(m_mon, &QUdpSocket::readyRead, this, &WpaCtrl::readEvents);
}

WpaCtrl::~WpaCtrl()
{
    if (m_attached && !m_monCookie.isEmpty())
        m_mon->writeDatagram(m_monCookie + " DETACH", QHostAddress::LocalHost, m_port);
}

QByteArray WpaCtrl::exchange(QUdpSocket *s, const QByteArray &msg, int timeoutMs)
{
    while (s->hasPendingDatagrams())                       // drop stale replies
        s->receiveDatagram();
    if (s->writeDatagram(msg, QHostAddress::LocalHost, m_port) < 0)
        return QByteArray();
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs) {
        if (!s->waitForReadyRead(int(timeoutMs - t.elapsed())))
            break;
        while (s->hasPendingDatagrams()) {
            QByteArray d = s->receiveDatagram().data();
            if (!d.startsWith('<'))                        // unsolicited event: not our reply
                return d;
        }
    }
    return QByteArray();
}

QByteArray WpaCtrl::cookie(QUdpSocket *s)
{
    QByteArray r = exchange(s, "GET_COOKIE", 400);
    return r.startsWith("COOKIE=") ? r.trimmed() : QByteArray();
}

QString WpaCtrl::request(const QString &cmd, int timeoutMs)
{
    for (int attempt = 0; attempt < 2; attempt++) {
        if (m_cookie.isEmpty())
            m_cookie = cookie(m_cmd);
        if (m_cookie.isEmpty()) {
            m_ok = false;
            return QString();
        }
        QByteArray r = exchange(m_cmd, m_cookie + ' ' + cmd.toLatin1(), timeoutMs);
        if (!r.isEmpty()) {
            m_ok = true;
            return QString::fromUtf8(r);
        }
        m_cookie.clear();                                  // wpa_supplicant restarted: new cookie
    }
    m_ok = false;
    return QString();
}

void WpaCtrl::attach()
{
    if (m_monCookie.isEmpty()) {
        disconnect(m_mon, &QUdpSocket::readyRead, this, &WpaCtrl::readEvents);
        m_monCookie = cookie(m_mon);
        if (!m_monCookie.isEmpty())
            m_attached = exchange(m_mon, m_monCookie + " ATTACH", 1000).startsWith("OK");
        connect(m_mon, &QUdpSocket::readyRead, this, &WpaCtrl::readEvents);
        if (!m_attached)
            m_monCookie.clear();
    }
}

void WpaCtrl::reattach()
{
    // wpa_supplicant keeps every ATTACH as a separate monitor, even from the same socket: detach the old one
    // first, or each event arrives twice
    if (!m_monCookie.isEmpty())
        exchange(m_mon, m_monCookie + " DETACH", 300);
    m_monCookie.clear();
    m_attached = false;
    attach();
}

void WpaCtrl::readEvents()
{
    while (m_mon->hasPendingDatagrams()) {
        QByteArray d = m_mon->receiveDatagram().data();
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (d == m_lastEvent && now - m_lastEventMs < 500)
            continue;                                      // duplicate from a second monitor registration
        m_lastEvent = d;
        m_lastEventMs = now;
        if (d.startsWith('<')) {
            int e = d.indexOf('>');
            emit event(QString::fromUtf8(e > 0 ? d.mid(e + 1) : d).trimmed());
        }
    }
}
