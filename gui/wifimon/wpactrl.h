// wpactrl.h - wpa_supplicant control interface over UDP (CONFIG_CTRL_IFACE=udp, as on OS/2)
// Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#pragma once
#include <QObject>
#include <QString>
#include <QByteArray>

class QUdpSocket;

class WpaCtrl : public QObject
{
    Q_OBJECT
public:
    explicit WpaCtrl(QObject *parent = nullptr, quint16 port = 9877);
    ~WpaCtrl() override;

    // Sends a command and waits for the reply (empty string and ok() false when wpa_supplicant does not answer).
    QString request(const QString &cmd, int timeoutMs = 1500);
    bool ok() const { return m_ok; }

    // Registers as a monitor: wpa_supplicant then sends its events ("<3>CTRL-EVENT-...") to us.
    void attach();
    void reattach();
    bool attached() const { return m_attached; }

signals:
    void event(const QString &text);

private slots:
    void readEvents();

private:
    QByteArray cookie(QUdpSocket *s);
    QByteArray exchange(QUdpSocket *s, const QByteArray &msg, int timeoutMs);

    QUdpSocket *m_cmd;
    QUdpSocket *m_mon;
    QByteArray  m_cookie;
    QByteArray  m_monCookie;
    quint16     m_port;
    bool        m_ok = false;
    bool        m_attached = false;
    QByteArray  m_lastEvent;       // the same event twice in a row (double ATTACH): shown once
    qint64      m_lastEventMs = 0;
};
