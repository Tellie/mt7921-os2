// systab.h - "System" tab: PROTOCOL.INI and the TCP/IP settings (inetcfg). Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#pragma once
#include <QWidget>

class QPlainTextEdit;
class QTabWidget;
class QLabel;
class QTableWidget;

class SystemTab : public QWidget
{
    Q_OBJECT
public:
    explicit SystemTab(QWidget *parent = nullptr);

public slots:
    void reload();

private slots:
    void saveCurrent();

protected:
    void showEvent(QShowEvent *e) override;

private:
    void loadProtocolIni();
    void loadInetcfg();

    QTabWidget     *m_tabs;
    QPlainTextEdit *m_proto;
    QTableWidget   *m_inet;
    QString         m_inetText;     // inetcfg.ini as text, for Save as
    QString         m_inetFile;
    QStringList     startupInetcfg() const;   // parameters set by inetcfg -s in STARTUP.CMD
    QLabel         *m_info;
    bool            m_loaded = false;
};
