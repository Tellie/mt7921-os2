// mainwindow.h - the WiFi GUI main window (phase 1: monitor next to XWLAN). Part of mt7921-os2. GPL-2.0.
#pragma once
#include <QMainWindow>
#include <QMap>
#include "drvstatus.h"

class QLabel;
class QProgressBar;
class QTableWidget;
class QPlainTextEdit;
class QTimer;
class WpaCtrl;
class TrafficGraph;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void refresh();                  // every second: driver status + wpa_supplicant STATUS
    void refreshNetworks();          // SCAN_RESULTS (or the driver's scan table)
    void scanNow();
    void onEvent(const QString &text);
    void saveDriverStatus();

private:
    QWidget *buildConnectionTab();
    QWidget *buildNetworksTab();
    QWidget *buildDriverTab();
    static QMap<QString, QString> keyValues(const QString &text);
    static int channelOf(int freqMHz);
    static QString securityOf(const QString &flags);

    WpaCtrl        *m_wpa;
    QTimer         *m_timer;
    DrvStatus       m_drv;
    bool            m_wpaWasOk = false;
    bool            m_haveLast = false;
    quint32         m_lastRx = 0, m_lastTx = 0;
    qint64          m_lastMs = 0;
    int             m_tick = 0;

    // connection tab
    QLabel *m_state, *m_ssid, *m_ap, *m_standard, *m_security, *m_ip, *m_signalText, *m_speed, *m_driver;
    QProgressBar *m_signal;
    // other tabs
    QTableWidget   *m_nets;
    TrafficGraph   *m_graph;
    QPlainTextEdit *m_events;
    QPlainTextEdit *m_raw;
};
