// mainwindow.cpp - the WiFi GUI main window (phase 1: monitor next to XWLAN). Part of mt7921-os2. GPL-2.0.
#include "mainwindow.h"
#include "wpactrl.h"
#include "trafficgraph.h"
#include "icons.h"
#include "systab.h"
#include "tools.h"
#include <QtWidgets>
#include <QNetworkInterface>
#include <QDateTime>
#include <QElapsedTimer>

static QElapsedTimer g_clock;

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), m_wpa(new WpaCtrl(this))
{
    g_clock.start();
    m_set = AppSettings::load();
    setWindowTitle(tr("WiFi Monitor - mt7921-os2"));
    setWindowIcon(Icons::wifi());

    auto *tabs = new QTabWidget(this);
    tabs->setIconSize(QSize(20, 20));
    tabs->addTab(buildConnectionTab(), Icons::wifi(), tr("Connection"));
    tabs->addTab(buildNetworksTab(), Icons::list(), tr("Networks"));
    tabs->addTab(buildProfilesTab(), Icons::wifi(), tr("Profiles"));
    m_graph = new TrafficGraph;
    tabs->addTab(m_graph, Icons::graph(), tr("Traffic"));
    m_events = new QPlainTextEdit;
    m_events->setReadOnly(true);
    m_events->setFont(monoFont());
    m_events->setMaximumBlockCount(1000);
    tabs->addTab(m_events, Icons::bell(), tr("Events"));
    tabs->addTab(buildDriverTab(), Icons::chip(), tr("Driver"));
    tabs->addTab(new SystemTab, Icons::gear(), tr("System"));
    setCentralWidget(tabs);
    resize(680, 480);

    // desktop monitor (small window on the desktop) and the menu
    m_desk = new DeskMonitor;
    connect(m_desk, &DeskMonitor::openMainWindow, this, &MainWindow::openFromDesk);
    connect(m_desk, &DeskMonitor::quitRequested, this, [this] { m_quitting = true; qApp->quit(); });
    connect(m_desk, &DeskMonitor::hidden, this, [this] {
        m_deskAct->setChecked(false);
        QSettings().setValue(QStringLiteral("deskmon/visible"), false);
        if (!isVisible())
            qApp->quit();
    });
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(Icons::gear(), tr("&Settings..."), this, &MainWindow::openSettings);
    file->addAction(tr("Save driver status..."), this, &MainWindow::saveDriverStatus);
    file->addSeparator();
    file->addAction(tr("E&xit"), this, [this] { m_quitting = true; qApp->quit(); });
    QMenu *conn = menuBar()->addMenu(tr("&Connection"));
    m_manageActions << conn->addAction(tr("&Start wpa_supplicant"), this, &MainWindow::startSupplicant)
                    << conn->addAction(tr("S&top wpa_supplicant"), this, &MainWindow::stopSupplicant);
    conn->addSeparator();
    m_manageActions << conn->addAction(tr("&Reconnect"), this, [this] {
                           m_wpa->request(QStringLiteral("REASSOCIATE"));
                           logEvent(tr("Reconnecting"));
                       })
                    << conn->addAction(tr("&Disconnect"), this, [this] {
                           m_wpa->request(QStringLiteral("DISCONNECT"));
                           logEvent(tr("Disconnected by the user"));
                       })
                    << conn->addAction(tr("Get a new &IP address (DHCP)"), this, &MainWindow::restartDhcp);
    QMenu *view = menuBar()->addMenu(tr("&View"));
    m_deskAct = view->addAction(Icons::monitor(), tr("&Desktop monitor"));
    m_deskAct->setCheckable(true);
    connect(m_deskAct, &QAction::toggled, this, &MainWindow::showDeskMonitor);
    QAction *top = view->addAction(tr("Desktop monitor always on &top"));
    top->setCheckable(true);
    top->setChecked(m_desk->onTop());
    connect(top, &QAction::toggled, m_desk, &DeskMonitor::setOnTop);

    // this dhclient (eCS port) sets the address and exits: it does not renew. Ask again every 12 hours
    // (the router's lease is 24 h) while we are connected.
    auto *renew = new QTimer(this);
    connect(renew, &QTimer::timeout, this, [this] {
        if (m_set.manage && m_set.dhcp && m_drv.joined) {
            logEvent(tr("Renewing the DHCP lease"));
            restartDhcp();
        }
    });
    renew->start(12 * 3600 * 1000);

    m_ifconfig = new QProcess(this);
    connect(m_ifconfig, &QProcess::finished, this, &MainWindow::readIfconfig);

    logEvent(tr("WiFi Monitor started"));

    connect(m_wpa, &WpaCtrl::event, this, &MainWindow::onEvent);
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &MainWindow::refresh);
    m_timer->start(1000);
    refresh();
    refreshNetworks();
    applyManageMode();
    if (m_set.manage) {
        logEvent(tr("WiFi Monitor manages the connection (interface %1)").arg(ifaceName()));
        if (m_set.autoStart && !m_wpa->ok())
            startSupplicant();
    }
}

void MainWindow::showDeskMonitor(bool on)
{
    if (m_deskAct->isChecked() != on)
        m_deskAct->setChecked(on);                 // calls us again through toggled()
    m_desk->setVisible(on);
    QSettings().setValue(QStringLiteral("deskmon/visible"), on);
}

void MainWindow::openFromDesk()
{
    showNormal();
    raise();
    activateWindow();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    // with the desktop monitor on, closing the window only hides it; the monitor keeps running
    if (!m_quitting && m_desk->isVisible()) {
        hide();
        e->ignore();
        return;
    }
    m_desk->close();
    e->accept();
    qApp->quit();
}

void MainWindow::logEvent(const QString &text)
{
    onEvent(QStringLiteral("* ") + text);
}

void MainWindow::readIfconfig()
{
    const QString out = QString::fromLocal8Bit(m_ifconfig->readAllStandardOutput());
    QRegularExpressionMatch m = QRegularExpression(QStringLiteral("inet\\s+(?:addr:)?(\\d+\\.\\d+\\.\\d+\\.\\d+)")).match(out);
    m_ifIp = m.hasMatch() && m.captured(1) != QLatin1String("0.0.0.0") ? m.captured(1) : QString();
}

QWidget *MainWindow::buildConnectionTab()
{
    auto *w = new QWidget;
    auto *form = new QFormLayout(w);
    auto label = [&](const QString &name) {
        auto *l = new QLabel(QStringLiteral("-"));
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(name, l);
        return l;
    };
    m_state = label(tr("State:"));
    m_ssid = label(tr("Network:"));
    m_ap = label(tr("Access point:"));
    m_standard = label(tr("WiFi standard:"));
    m_security = label(tr("Security:"));
    m_ip = label(tr("IP address:"));
    m_signal = new QProgressBar;
    m_signal->setRange(0, 100);
    m_signal->setTextVisible(false);
    m_signal->setMaximumHeight(14);
    m_signalText = new QLabel(QStringLiteral("-"));
    auto *sig = new QHBoxLayout;
    sig->addWidget(m_signal, 1);
    sig->addWidget(m_signalText);
    form->addRow(tr("Signal:"), sig);
    m_speed = label(tr("Throughput:"));
    m_driver = label(tr("Driver:"));
    QFont big = m_ssid->font();
    big.setPointSize(big.pointSize() + 2);
    big.setBold(true);
    m_ssid->setFont(big);
    return w;
}

QWidget *MainWindow::buildNetworksTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    m_nets = new QTableWidget(0, 5);
    m_nets->setHorizontalHeaderLabels({tr("Network"), tr("Signal"), tr("Channel"), tr("Security"), tr("BSSID")});
    m_nets->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_nets->verticalHeader()->hide();
    m_nets->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_nets->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_nets->setSortingEnabled(true);
    v->addWidget(m_nets);
    auto *b = new QPushButton(tr("Scan"));
    connect(b, &QPushButton::clicked, this, &MainWindow::scanNow);
    m_connectBtn = new QPushButton(Icons::wifi(), tr("Connect..."));
    connect(m_connectBtn, &QPushButton::clicked, this, &MainWindow::connectToSelected);
    connect(m_nets, &QTableWidget::cellDoubleClicked, this, [this] {
        if (m_set.manage)
            connectToSelected();
    });
    auto *h = new QHBoxLayout;
    h->addWidget(m_connectBtn);
    h->addStretch();
    h->addWidget(b);
    v->addLayout(h);
    return w;
}

QWidget *MainWindow::buildDriverTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    m_raw = new QPlainTextEdit;
    m_raw->setReadOnly(true);
    m_raw->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_raw->setFont(monoFont());
    v->addWidget(m_raw);
    auto *h = new QHBoxLayout;
    h->addStretch();
    auto *save = new QPushButton(tr("Save as..."));
    connect(save, &QPushButton::clicked, this, &MainWindow::saveDriverStatus);
    h->addWidget(save);
    v->addLayout(h);
    return w;
}

QMap<QString, QString> MainWindow::keyValues(const QString &text)
{
    QMap<QString, QString> m;
    for (const QString &l : text.split(QLatin1Char('\n'))) {
        int e = l.indexOf(QLatin1Char('='));
        if (e > 0)
            m.insert(l.left(e).trimmed(), l.mid(e + 1).trimmed());
    }
    return m;
}

int MainWindow::channelOf(int f)
{
    if (f == 2484) return 14;
    if (f >= 2412 && f < 2484) return (f - 2407) / 5;
    if (f >= 5000 && f < 5900) return (f - 5000) / 5;
    return 0;
}

QString MainWindow::securityOf(const QString &flags)
{
    bool sae = flags.contains(QLatin1String("SAE"));
    bool psk = flags.contains(QLatin1String("PSK"));
    if (sae && psk) return tr("WPA2/WPA3");
    if (sae) return tr("WPA3");
    if (flags.contains(QLatin1String("WPA2")) || flags.contains(QLatin1String("RSN"))) return tr("WPA2");
    if (flags.contains(QLatin1String("WPA"))) return tr("WPA");
    if (flags.contains(QLatin1String("WEP"))) return tr("WEP");
    return tr("Open");
}

void MainWindow::refresh()
{
    m_drv = DrvStatus::read();
    // wpa_supplicant not running: ask again only every 5 s (a missing answer costs a timeout)
    QString st;
    if (m_wpaWasOk || m_tick % 5 == 0)
        st = m_wpa->request(QStringLiteral("STATUS"), 500);
    const bool wpaOk = m_wpaWasOk || m_tick % 5 == 0 ? m_wpa->ok() : false;
    if (wpaOk && !m_wpaWasOk) {
        m_wpa->reattach();                                    // (re)started wpa_supplicant: events again
        logEvent(m_wpa->attached() ? tr("wpa_supplicant found, listening to its events")
                                   : tr("wpa_supplicant found, but it refused ATTACH (no events)"));
    } else if (!wpaOk && m_wpaWasOk) {
        logEvent(tr("wpa_supplicant stopped or not reachable"));
    } else if (wpaOk && !m_wpa->attached() && m_tick % 10 == 0) {
        m_wpa->attach();                                      // try again every 10 s
        if (m_wpa->attached())
            logEvent(tr("listening to wpa_supplicant events"));
    }
    m_wpaWasOk = wpaOk;
    const QMap<QString, QString> kv = keyValues(st);

    // state
    QString state = kv.value(QStringLiteral("wpa_state"));
    if (!wpaOk)
        state = m_drv.joined ? tr("Connected (wpa_supplicant not reachable)") : tr("wpa_supplicant not running");
    else if (state == QLatin1String("COMPLETED"))
        state = tr("Connected");
    else if (state == QLatin1String("SCANNING"))
        state = tr("Scanning");
    else if (state == QLatin1String("DISCONNECTED") || state == QLatin1String("INACTIVE"))
        state = tr("Not connected");
    else if (!state.isEmpty())
        state = tr("Connecting (%1)").arg(state.toLower());
    m_state->setText(state);
    if (state != m_lastState) {
        logEvent(tr("State: %1").arg(state));
        m_lastState = state;
    }

    const bool connected = m_drv.joined;
    m_ssid->setText(connected ? kv.value(QStringLiteral("ssid"), QStringLiteral("-")) : QStringLiteral("-"));
    const int freq = kv.value(QStringLiteral("freq")).toInt();
    const int ch = connected ? m_drv.channel : 0;
    QString band = ch > 14 ? QStringLiteral("5 GHz") : QStringLiteral("2.4 GHz");
    m_ap->setText(connected ? QStringLiteral("%1  (%2, channel %3)")
                                  .arg(kv.value(QStringLiteral("bssid"), m_drv.bssid)).arg(band).arg(ch)
                            : QStringLiteral("-"));
    Q_UNUSED(freq);

    if (connected) {
        QString std = m_drv.he ? tr("WiFi 6 (802.11ax)") : m_drv.vht80 ? tr("WiFi 5 (802.11ac)")
                                                                        : tr("WiFi 4 (802.11n)");
        QString width = m_drv.vht80 ? QStringLiteral("80 MHz") : m_drv.ht40 ? QStringLiteral("40 MHz")
                                                                           : QStringLiteral("20 MHz");
        m_standard->setText(tr("%1, %2, %3 streams").arg(std, width).arg(m_drv.nss));
        QString km = kv.value(QStringLiteral("key_mgmt"));
        QString sec = m_drv.sae || km.contains(QLatin1String("SAE")) ? tr("WPA3-Personal (SAE)")
                    : km.contains(QLatin1String("PSK")) ? tr("WPA2-Personal")
                    : km.isEmpty() ? (m_drv.rsn ? tr("WPA2") : tr("Open")) : km;
        if (m_drv.pmf)
            sec += tr(", protected management frames");
        m_security->setText(sec);
    } else {
        m_standard->setText(QStringLiteral("-"));
        m_security->setText(QStringLiteral("-"));
    }

    // IP address of lan1 (the WiFi interface), or what wpa_supplicant knows
    QString ip = kv.value(QStringLiteral("ip_address"));
    for (const QNetworkInterface &ni : QNetworkInterface::allInterfaces()) {
        if (ni.name() == QLatin1String("lan1"))
            for (const QNetworkAddressEntry &a : ni.addressEntries())
                if (a.ip().protocol() == QAbstractSocket::IPv4Protocol && !a.ip().isNull())
                    ip = a.ip().toString();
    }
    if (ip.isEmpty())                                         // interface not called lan1: first LAN address
        for (const QNetworkInterface &ni : QNetworkInterface::allInterfaces())
            if (!(ni.flags() & QNetworkInterface::IsLoopBack) && (ni.flags() & QNetworkInterface::IsUp))
                for (const QNetworkAddressEntry &a : ni.addressEntries())
                    if (ip.isEmpty() && a.ip().protocol() == QAbstractSocket::IPv4Protocol &&
                        !a.ip().isNull() && !a.ip().toString().startsWith(QLatin1String("0.")))
                        ip = a.ip().toString();
    // Qt does not always see the OS/2 interfaces: ask "ifconfig lanN" every 5 s (N from LANNUM=)
    if (m_tick % 5 == 0 && m_ifconfig->state() == QProcess::NotRunning)
        m_ifconfig->start(findTool(QStringLiteral("ifconfig")),
                          {QStringLiteral("lan%1").arg(m_drv.lanNum >= 0 ? m_drv.lanNum : 1)});
    if ((ip.isEmpty() || ip == QLatin1String("0.0.0.0")) && !m_ifIp.isEmpty())
        ip = m_ifIp;
    if (ip == QLatin1String("0.0.0.0"))
        ip.clear();
    m_ip->setText(ip.isEmpty() ? QStringLiteral("-") : ip);
    if (m_set.manage && m_set.dhcp && connected && ip.isEmpty() && wpaOk &&
        kv.value(QStringLiteral("wpa_state")) == QLatin1String("COMPLETED") &&
        (!m_dhcpClock.isValid() || m_dhcpClock.elapsed() > 60000))
        runDhcp();                                  // connected but still no address: try again
    if (ip != m_lastIp) {
        if (!ip.isEmpty())
            logEvent(tr("IP address %1").arg(ip));
        m_lastIp = ip;
    }

    // signal: the joined AP in the driver's scan table (channel + SSID), strongest entry
    int dbm = 0;
    if (connected)
        for (const DrvNet &n : m_drv.nets)
            if (n.channel == ch && n.ssid == kv.value(QStringLiteral("ssid")) && (dbm == 0 || n.dbm > dbm))
                dbm = n.dbm;
    m_signal->setValue(dbm ? qBound(0, (dbm + 90) * 100 / 60, 100) : 0);
    m_signalText->setText(dbm ? tr("%1 dBm").arg(dbm) : QStringLiteral("-"));

    // throughput from the driver's byte counters
    const qint64 now = g_clock.elapsed();
    double down = 0, up = 0;
    if (m_drv.haveBytes) {
        if (m_haveLast && now > m_lastMs) {
            double s = double(now - m_lastMs) / 1000.0;
            down = double(quint32(m_drv.rxBytes - m_lastRx)) / 1024.0 / s;
            up = double(quint32(m_drv.txBytes - m_lastTx)) / 1024.0 / s;
        }
        m_lastRx = m_drv.rxBytes;
        m_lastTx = m_drv.txBytes;
        m_lastMs = now;
        m_haveLast = true;
        m_graph->addSample(down, up);
        m_speed->setText(tr("down %1 KB/s, up %2 KB/s").arg(down, 0, 'f', 0).arg(up, 0, 'f', 0));
    } else {
        m_speed->setText(tr("needs driver 0.57 or later"));
    }
    m_driver->setText(m_drv.ok ? m_drv.driver : tr("\\DEV\\WRND32$ not found (driver not loaded?)"));

    // roaming between the router and the mesh point
    const QString bssid = connected ? kv.value(QStringLiteral("bssid"), m_drv.bssid) : QString();
    if (!bssid.isEmpty() && !m_lastBssid.isEmpty() && bssid != m_lastBssid)
        logEvent(tr("Access point changed to %1 (channel %2)").arg(bssid).arg(ch));
    if (!bssid.isEmpty())
        m_lastBssid = bssid;

    // desktop monitor
    LinkSnapshot s;
    s.wpaOk = wpaOk;
    s.connected = connected;
    s.ssid = kv.value(QStringLiteral("ssid"));
    s.standard = !connected ? QString() : m_drv.he ? QStringLiteral("WiFi 6")
               : m_drv.vht80 ? QStringLiteral("WiFi 5") : QStringLiteral("WiFi 4");
    s.channel = ch;
    s.dbm = dbm;
    s.ip = ip;
    s.down = down;
    s.up = up;
    m_desk->setSnapshot(s);
    const int iconKey = connected ? Icons::signalBars(dbm) : -1;
    if (iconKey != m_iconKey) {                               // new icon only when the bars change
        setWindowIcon(Icons::wifi(qMax(iconKey, 0), connected ? Icons::signalColor(dbm) : QColor(0x90, 0x90, 0x90)));
        m_iconKey = iconKey;
    }

    if (m_raw->isVisible())
        m_raw->setPlainText(m_drv.text);
    if (++m_tick % 10 == 0) {
        refreshNetworks();
        refreshProfiles();
    }
}

void MainWindow::refreshNetworks()
{
    struct Row { QString ssid; int dbm; int ch; QString sec, bssid; };
    QList<Row> rows;
    const QString r = m_wpa->ok() ? m_wpa->request(QStringLiteral("SCAN_RESULTS"), 1000) : QString();
    const QStringList lines = r.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (int i = 1; i < lines.size(); i++) {                   // line 0 is the header
        const QStringList f = lines[i].split(QLatin1Char('\t'));
        if (f.size() < 4)
            continue;
        rows.append(Row{f.size() > 4 ? f[4] : QString(), f[2].toInt(), channelOf(f[1].toInt()),
                     securityOf(f[3]), f[0]});
    }
    if (rows.isEmpty())                                        // no wpa_supplicant: the driver's scan table
        for (const DrvNet &n : m_drv.nets)
            rows.append(Row{n.ssid, n.dbm, n.channel, QString(), QString()});

    m_nets->setSortingEnabled(false);
    m_nets->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); i++) {
        const Row &x = rows[i];
        auto *name = new QTableWidgetItem(x.ssid.isEmpty() ? tr("(hidden)") : x.ssid);
        auto *sig = new QTableWidgetItem;
        sig->setData(Qt::DisplayRole, x.dbm);
        auto *ch = new QTableWidgetItem;
        ch->setData(Qt::DisplayRole, x.ch);
        m_nets->setItem(i, 0, name);
        m_nets->setItem(i, 1, sig);
        m_nets->setItem(i, 2, ch);
        m_nets->setItem(i, 3, new QTableWidgetItem(x.sec));
        m_nets->setItem(i, 4, new QTableWidgetItem(x.bssid));
    }
    m_nets->setSortingEnabled(true);
    m_nets->sortByColumn(1, Qt::DescendingOrder);
}

void MainWindow::scanNow()
{
    m_wpa->request(QStringLiteral("SCAN"));
    QTimer::singleShot(5000, this, &MainWindow::refreshNetworks);
}

void MainWindow::onEvent(const QString &text)
{
    // scan bookkeeping only clutters the list
    if (text.startsWith(QLatin1String("CTRL-EVENT-BSS-ADDED")) || text.startsWith(QLatin1String("CTRL-EVENT-BSS-REMOVED")) ||
        text.startsWith(QLatin1String("CTRL-EVENT-SCAN-STARTED")) || text.startsWith(QLatin1String("CTRL-EVENT-SCAN-RESULTS")))
        return;
    m_events->appendPlainText(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss  ")) + text);
    if (!m_set.manage || text.startsWith(QLatin1String("* ")))
        return;
    if (text.startsWith(QLatin1String("CTRL-EVENT-CONNECTED"))) {
        refreshProfiles();
        if (m_set.dhcp && m_lastIp.isEmpty())
            runDhcp();                              // straight away, not after XWLAN's delay
    } else if (text.startsWith(QLatin1String("CTRL-EVENT-DISCONNECTED"))) {
        refreshProfiles();
    } else if (text.startsWith(QLatin1String("CTRL-EVENT-AUTH-REJECT"))) {
        // The AP refused the WPA3 (SAE) login, often status 30 "try again later" right after a reboot: the AP
        // still has our old PMF-protected connection. wpa_supplicant would wait 60 s for a timeout; start a
        // new attempt after 3 s instead (at most 3 times in a row).
        if (m_authRetries < 3) {
            m_authRetries++;
            logEvent(tr("Login refused by the access point, new attempt in 3 s"));
            QTimer::singleShot(3000, this, [this] {
                m_wpa->request(QStringLiteral("DISCONNECT"));
                m_wpa->request(QStringLiteral("REASSOCIATE"));
            });
        }
    }
    if (text.startsWith(QLatin1String("CTRL-EVENT-CONNECTED")))
        m_authRetries = 0;
}

void MainWindow::saveDriverStatus()
{
    QString fn = QFileDialog::getSaveFileName(this, tr("Save driver status"), QStringLiteral("C:/st.txt"),
                                              tr("Text files (*.txt)"));
    if (fn.isEmpty())
        return;
    QFile f(fn);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text))
        f.write(DrvStatus::read().text.toLatin1());
}
