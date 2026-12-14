// mainwindow.h - the WiFi GUI main window (phase 1: monitor next to XWLAN). Part of mt7921-os2. GPL-2.0.
#pragma once
#include <QMainWindow>
#include <QMap>
#include "drvstatus.h"
#include "deskmon.h"
#include "settings.h"
#include <QElapsedTimer>
#include <QList>

class QLabel;
class QProgressBar;
class QTableWidget;
class QPlainTextEdit;
class QTimer;
class WpaCtrl;
class TrafficGraph;
class QProcess;
class QAction;
class QPushButton;
class QListWidget;
class QStackedWidget;
class SettingsDialog;
namespace Ui { class Gauge; class Chip; }
#include <QDateTime>

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    DeskMonitor *deskMonitor() const { return m_desk; }
    void showDeskMonitor(bool on);

protected:
    void closeEvent(QCloseEvent *e) override;

private slots:
    void refresh();                  // every second: driver status + wpa_supplicant STATUS
    void refreshNetworks();          // SCAN_RESULTS (or the driver's scan table)
    void scanNow();
    void onEvent(const QString &text);
    void saveDriverStatus();
    void readIfconfig();
    void openFromDesk();
    // phase 2 (connmgr.cpp)
    void openSettings();
    void startSupplicant();
    void stopSupplicant();
    void runDhcp();
    void restartDhcp();
    void refreshProfiles();
    void connectToSelected();
    void saveSettingsPage();

private:
    // v0.6 layout: sidebar with pages
    QWidget *buildSidebar();
    void addPage(QWidget *page, const QIcon &icon, const QString &name);
    void showPage(QWidget *page);
    QWidget *wrapPage(const QString &title, QWidget *content);
    QWidget *buildStatsPage();
    QWidget *buildAdapterPage();
    QWidget *buildSettingsPage();
    void fillSettingsPage();
    void updateAdapterPage();
    QListWidget    *m_nav = nullptr;
    QStackedWidget *m_pages = nullptr;
    QWidget        *m_settingsPage = nullptr, *m_settingsHost = nullptr;
    SettingsDialog *m_settingsDlg = nullptr;
    QString         m_gateway;
    // session (since the connection came up)
    QDateTime       m_connSince;
    bool            m_wasConnected = false;
    quint32         m_sessRx0 = 0, m_sessTx0 = 0, m_sessFrRx0 = 0, m_sessFrTx0 = 0;
    double          m_peakDown = 0, m_peakUp = 0;

    QWidget *buildConnectionTab();
    QWidget *buildNetworksTab();
    QWidget *buildDriverTab();
    QWidget *buildProfilesTab();
    QString ifaceName() const;
    bool ensureConfigFile();
    void applyManageMode();

    AppSettings     m_set;
    QElapsedTimer   m_dhcpClock;
    QProcess       *m_dhcp = nullptr;
    bool            m_dhcpWindowed = false;
    int             m_authRetries = 0;
    QList<QAction *> m_manageActions;
    QPushButton    *m_connectBtn = nullptr;
    QTableWidget   *m_profiles = nullptr;
    QWidget        *m_profilesTabWidget = nullptr;
    QLabel         *m_profilesHint = nullptr;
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

    // own events (state changes seen by the GUI) and the IP from "ifconfig lanN"
    void logEvent(const QString &text);
    QString         m_lastState, m_lastBssid, m_lastIp;
    bool            m_lastAttached = false;
    QProcess       *m_ifconfig = nullptr;
    QString         m_ifIp;
    DeskMonitor    *m_desk;
    QAction        *m_deskAct;
    bool            m_quitting = false;
    int             m_iconKey = -2;

    // connection page
    QLabel *m_hdrIcon, *m_ssid, *m_state, *m_hdrBars, *m_signalText;
    QLabel *m_band, *m_channel, *m_standard, *m_ba, *m_ap;
    QLabel *m_ip, *m_gw, *m_mac, *m_security, *m_pmf;
    QProgressBar *m_downBar, *m_upBar;
    QLabel *m_downText, *m_upText;
    QLabel *m_dur, *m_rxMB, *m_txMB, *m_frRx, *m_frTx;
    QLabel *m_ackErr, *m_dropped, *m_irqs, *m_driver;
    // statistics page
    Ui::Gauge *m_gDown, *m_gUp;
    Ui::Chip  *m_tFrRx, *m_tFrTx, *m_tAck, *m_tDrop;
    // adapter page
    QLabel *m_adDev, *m_adPci, *m_adDrv, *m_adFw, *m_adMac, *m_adIf;
    Ui::Chip *m_cRadio, *m_cFw, *m_cIrq, *m_cNdis;
    QList<Ui::Chip *> m_caps;
    // other tabs
    QTableWidget   *m_nets;
    TrafficGraph   *m_graph;
    QPlainTextEdit *m_events;
    QPlainTextEdit *m_raw;
};
