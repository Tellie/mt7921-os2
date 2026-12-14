// mainwindow.cpp - the WiFi GUI main window (phase 1: monitor next to XWLAN). Part of mt7921-os2. GPL-2.0.
#include "mainwindow.h"
#include "wpactrl.h"
#include "trafficgraph.h"
#include "icons.h"
#include "systab.h"
#include "tools.h"
#include "ui.h"
#include "settingsdlg.h"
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

    // v0.6: sidebar on the left, pages on the right (like a control panel)
    auto *central = new QWidget(this);
    auto *row = new QHBoxLayout(central);
    row->setContentsMargins(6, 6, 6, 6);
    row->setSpacing(8);
    m_pages = new QStackedWidget;
    row->addWidget(buildSidebar());
    row->addWidget(m_pages, 1);
    setCentralWidget(central);

    m_events = new QPlainTextEdit;
    m_events->setReadOnly(true);
    m_events->setFont(monoFont());
    m_events->setMaximumBlockCount(1000);
    m_graph = new TrafficGraph;
    addPage(wrapPage(tr("Connection"), buildConnectionTab()), Icons::wifi(), tr("Connection"));
    addPage(wrapPage(tr("WiFi networks (scan)"), buildNetworksTab()), Icons::list(), tr("Networks"));
    addPage(wrapPage(tr("Saved profiles"), buildProfilesTab()), Icons::folder(), tr("Profiles"));
    addPage(wrapPage(tr("Statistics"), buildStatsPage()), Icons::graph(), tr("Statistics"));
    addPage(wrapPage(tr("WiFi adapter"), buildAdapterPage()), Icons::adapter(), tr("Adapter"));
    addPage(wrapPage(tr("Log book"), m_events), Icons::log(), tr("Log book"));
    addPage(wrapPage(tr("Driver status"), buildDriverTab()), Icons::chip(), tr("Driver"));
    addPage(wrapPage(tr("System"), new SystemTab), Icons::gear(), tr("System"));
    m_settingsPage = wrapPage(tr("Settings"), buildSettingsPage());
    addPage(m_settingsPage, Icons::tools(), tr("Settings"));
    m_nav->setCurrentRow(0);
    resize(860, 600);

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

QWidget *MainWindow::buildSidebar()
{
    auto *side = new QFrame;
    side->setFrameShape(QFrame::StyledPanel);
    side->setFixedWidth(170);
    auto *v = new QVBoxLayout(side);
    v->setContentsMargins(6, 8, 6, 8);
    v->setSpacing(6);
    auto *logo = new QLabel;
    logo->setPixmap(Icons::logo(72));
    logo->setAlignment(Qt::AlignHCenter);
    v->addWidget(logo);
    auto *name = new QLabel(tr("WiFi Monitor"));
    QFont f = name->font();
    f.setBold(true);
    f.setPointSize(f.pointSize() + 1);
    name->setFont(f);
    name->setAlignment(Qt::AlignHCenter);
    v->addWidget(name);
    auto *ver = new QLabel(tr("Version %1").arg(QStringLiteral("0.6")));
    ver->setFont(f);
    ver->setAlignment(Qt::AlignHCenter);
    v->addWidget(ver);
    v->addSpacing(6);

    m_nav = new QListWidget;
    m_nav->setIconSize(QSize(24, 24));
    m_nav->setFrameShape(QFrame::NoFrame);
    m_nav->setSpacing(2);
    m_nav->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; }"
        "QListWidget::item { padding: 5px 4px; border: 1px solid #c8ced6; border-radius: 3px; background: #f2f4f6; }"
        "QListWidget::item:selected { background: #1c4fa0; color: white; border-color: #123675; }"));
    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    connect(m_nav, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_pages->widget(row) == m_settingsPage)
            fillSettingsPage();                          // fresh values each time the page is opened
        if (m_pages->widget(row) && m_pages->widget(row)->findChild<QPlainTextEdit *>() == m_raw)
            m_raw->setPlainText(m_drv.text);
    });
    v->addWidget(m_nav, 1);

    auto *mon = new QLabel;
    mon->setPixmap(Icons::monitor().pixmap(40, 40));
    mon->setAlignment(Qt::AlignHCenter);
    v->addWidget(mon);
    auto *on = new QPushButton(tr("Status window ON"));
    auto *off = new QPushButton(tr("Status window OFF"));
    connect(on, &QPushButton::clicked, this, [this] { showDeskMonitor(true); });
    connect(off, &QPushButton::clicked, this, [this] { showDeskMonitor(false); });
    v->addWidget(on);
    v->addWidget(off);
    return side;
}

void MainWindow::addPage(QWidget *page, const QIcon &icon, const QString &name)
{
    m_pages->addWidget(page);
    m_nav->addItem(new QListWidgetItem(icon, name));
}

void MainWindow::showPage(QWidget *page)
{
    const int i = m_pages->indexOf(page);
    if (i >= 0)
        m_nav->setCurrentRow(i);
    showNormal();
    raise();
}

QWidget *MainWindow::wrapPage(const QString &title, QWidget *content)
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);
    v->addWidget(Ui::pageTitle(title));
    v->addWidget(content, 1);
    return w;
}

QWidget *MainWindow::buildConnectionTab()
{
    auto *w = new QWidget;
    auto *g = new QGridLayout(w);
    g->setContentsMargins(0, 0, 0, 0);
    g->setSpacing(8);

    // header card: big WiFi symbol, network name, state, signal bars
    auto *card = new QFrame;
    card->setFrameShape(QFrame::StyledPanel);
    auto *ch = new QHBoxLayout(card);
    m_hdrIcon = new QLabel;
    m_hdrIcon->setPixmap(Icons::wifi(0, QColor(0x90, 0x90, 0x90)).pixmap(56, 56));
    ch->addWidget(m_hdrIcon);
    auto *cv = new QVBoxLayout;
    m_ssid = new QLabel(QStringLiteral("-"));
    QFont big = m_ssid->font();
    big.setPointSize(big.pointSize() + 5);
    big.setBold(true);
    m_ssid->setFont(big);
    m_state = new QLabel(QStringLiteral("-"));
    QFont sf = m_state->font();
    sf.setPointSize(sf.pointSize() + 1);
    m_state->setFont(sf);
    cv->addWidget(m_ssid);
    cv->addWidget(m_state);
    ch->addLayout(cv, 1);
    auto *sv = new QVBoxLayout;
    m_hdrBars = new QLabel;
    m_hdrBars->setPixmap(Ui::signalBars(0, 32));
    m_hdrBars->setAlignment(Qt::AlignHCenter);
    m_signalText = new QLabel(QStringLiteral("-"));
    QFont bf = m_signalText->font();
    bf.setBold(true);
    m_signalText->setFont(bf);
    m_signalText->setAlignment(Qt::AlignHCenter);
    sv->addWidget(m_hdrBars);
    sv->addWidget(m_signalText);
    ch->addLayout(sv);
    g->addWidget(card, 0, 0, 1, 2);

    auto *radio = new Ui::Section(tr("Radio"));
    m_band = radio->addRow(tr("Band"));
    m_channel = radio->addRow(tr("Channel"));
    m_standard = radio->addRow(tr("Radio standard"));
    m_ba = radio->addRow(tr("Block-Ack"));
    m_ap = radio->addRow(tr("Access point"));
    g->addWidget(radio, 1, 0);

    auto *net = new Ui::Section(tr("Network and security"));
    m_ip = net->addRow(tr("IP address"));
    m_gw = net->addRow(tr("Gateway"));
    m_mac = net->addRow(tr("MAC address"));
    m_security = net->addRow(tr("Security"));
    m_pmf = net->addRow(tr("PMF (802.11w)"));
    g->addWidget(net, 1, 1);

    auto *thr = new Ui::Section(tr("Throughput"));
    auto bar = [](const QString &color) {
        auto *b = new QProgressBar;
        b->setRange(0, 1000);
        b->setTextVisible(false);
        b->setMaximumHeight(12);
        b->setStyleSheet(QStringLiteral("QProgressBar { border: 1px solid #b8c0c8; background: #eceff2; }"
                                        "QProgressBar::chunk { background: %1; }").arg(color));
        return b;
    };
    m_downBar = bar(QStringLiteral("#1c4fa0"));
    m_upBar = bar(QStringLiteral("#e67e22"));
    m_downText = Ui::valueLabel();
    m_upText = Ui::valueLabel();
    auto *dl = new QHBoxLayout;
    dl->addWidget(m_downBar, 1);
    dl->addWidget(m_downText);
    auto *ul = new QHBoxLayout;
    ul->addWidget(m_upBar, 1);
    ul->addWidget(m_upText);
    auto *dw = new QWidget;
    dw->setLayout(dl);
    auto *uw = new QWidget;
    uw->setLayout(ul);
    dl->setContentsMargins(0, 0, 0, 0);
    ul->setContentsMargins(0, 0, 0, 0);
    thr->addWidgetRow(tr("Received"), dw);
    thr->addWidgetRow(tr("Sent"), uw);
    g->addWidget(thr, 2, 0, 1, 2);

    auto *ses = new Ui::Section(tr("Session"));
    m_dur = ses->addRow(tr("Duration"));
    m_rxMB = ses->addRow(tr("Received"));
    m_txMB = ses->addRow(tr("Sent"));
    m_frRx = ses->addRow(tr("Frames received"));
    m_frTx = ses->addRow(tr("Frames sent"));
    g->addWidget(ses, 3, 0);

    auto *q = new Ui::Section(tr("Quality"));
    m_ackErr = q->addRow(tr("ACK errors"));
    m_dropped = q->addRow(tr("Dropped"));
    m_irqs = q->addRow(tr("Interrupts"));
    m_driver = q->addRow(tr("Driver"));
    g->addWidget(q, 3, 1);
    g->setRowStretch(4, 1);
    g->setColumnStretch(0, 1);
    g->setColumnStretch(1, 1);
    return w;
}

QWidget *MainWindow::buildNetworksTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    m_nets = new QTableWidget(0, 6);
    m_nets->setHorizontalHeaderLabels({tr("SSID (network name)"), tr("BSSID (MAC address)"), tr("Band"),
                                       tr("Channel"), tr("Signal"), tr("Security")});
    m_nets->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_nets->verticalHeader()->hide();
    m_nets->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_nets->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_nets->setSelectionMode(QAbstractItemView::SingleSelection);
    m_nets->setAlternatingRowColors(true);
    m_nets->setIconSize(QSize(20, 16));
    m_nets->setSortingEnabled(true);
    v->addWidget(m_nets);
    auto *scan = new QPushButton(Icons::list(), tr("Start scan"));
    connect(scan, &QPushButton::clicked, this, &MainWindow::scanNow);
    m_connectBtn = new QPushButton(Icons::wifi(), tr("Connect..."));
    connect(m_connectBtn, &QPushButton::clicked, this, &MainWindow::connectToSelected);
    connect(m_nets, &QTableWidget::cellDoubleClicked, this, [this] {
        if (m_set.manage)
            connectToSelected();
    });
    auto *dis = new QPushButton(tr("Disconnect"));
    connect(dis, &QPushButton::clicked, this, [this] {
        m_wpa->request(QStringLiteral("DISCONNECT"));
        logEvent(tr("Disconnected by the user"));
    });
    auto *ref = new QPushButton(tr("Refresh"));
    connect(ref, &QPushButton::clicked, this, &MainWindow::refreshNetworks);
    auto *h = new QHBoxLayout;
    h->addWidget(scan);
    h->addStretch();
    h->addWidget(m_connectBtn);
    h->addWidget(dis);
    h->addWidget(ref);
    v->addLayout(h);
    return w;
}

QWidget *MainWindow::buildStatsPage()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    auto *gauges = new QHBoxLayout;
    m_gDown = new Ui::Gauge(tr("Received"));
    m_gUp = new Ui::Gauge(tr("Sent"));
    for (Ui::Gauge *gg : {m_gDown, m_gUp}) {
        auto *f = new QFrame;
        f->setFrameShape(QFrame::StyledPanel);
        auto *l = new QVBoxLayout(f);
        l->addWidget(gg);
        gauges->addWidget(f, 1);
    }
    v->addLayout(gauges);
    auto *gf = new Ui::Section(tr("History (3 minutes)"));
    gf->addFull(m_graph);
    m_graph->setMinimumHeight(160);
    v->addWidget(gf, 1);
    auto *tiles = new QHBoxLayout;
    m_tFrRx = new Ui::Chip(QString());
    m_tFrTx = new Ui::Chip(QString());
    m_tAck = new Ui::Chip(QString());
    m_tDrop = new Ui::Chip(QString());
    for (Ui::Chip *t : {m_tFrRx, m_tFrTx, m_tAck, m_tDrop})
        tiles->addWidget(t, 1);
    v->addLayout(tiles);
    return w;
}

QWidget *MainWindow::buildAdapterPage()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    auto *card = new QFrame;
    card->setFrameShape(QFrame::StyledPanel);
    auto *h = new QHBoxLayout(card);
    auto *pic = new QLabel;
    pic->setPixmap(Icons::adapter().pixmap(96, 96));
    h->addWidget(pic);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(18);
    auto row = [&](int r, const QString &name) {
        auto *n = new QLabel(name);
        n->setStyleSheet(QStringLiteral("QLabel { color: #404850; }"));
        auto *val = Ui::valueLabel();
        grid->addWidget(n, r, 0);
        grid->addWidget(val, r, 1);
        return val;
    };
    m_adDev = row(0, tr("Device"));
    m_adPci = row(1, tr("PCI ID"));
    m_adDrv = row(2, tr("Driver"));
    m_adFw = row(3, tr("Firmware"));
    m_adMac = row(4, tr("MAC address"));
    m_adIf = row(5, tr("Interface"));
    grid->setColumnStretch(1, 1);
    h->addLayout(grid, 1);
    v->addWidget(card);

    auto *st = new QHBoxLayout;
    m_cRadio = new Ui::Chip(QString());
    m_cFw = new Ui::Chip(QString());
    m_cIrq = new Ui::Chip(QString());
    m_cNdis = new Ui::Chip(QString());
    for (Ui::Chip *c : {m_cRadio, m_cFw, m_cIrq, m_cNdis})
        st->addWidget(c, 1);
    v->addLayout(st);

    auto *capsBox = new Ui::Section(tr("Capabilities"));
    auto *caps = new QHBoxLayout;
    for (const QString &s : {QStringLiteral("2.4 GHz"), QStringLiteral("5 GHz"), QStringLiteral("802.11n"),
                             QStringLiteral("802.11ac"), QStringLiteral("802.11ax"), QStringLiteral("Block-Ack"),
                             QStringLiteral("WPA2"), QStringLiteral("WPA3"), QStringLiteral("PMF")}) {
        auto *c = new Ui::Chip(s);
        m_caps << c;
        caps->addWidget(c);
    }
    caps->addStretch();
    auto *cw = new QWidget;
    caps->setContentsMargins(0, 4, 0, 4);
    cw->setLayout(caps);
    capsBox->addFull(cw);
    v->addWidget(capsBox);
    v->addStretch();
    return w;
}

QWidget *MainWindow::buildSettingsPage()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    m_settingsHost = new QWidget;
    auto *hl = new QVBoxLayout(m_settingsHost);
    hl->setContentsMargins(0, 0, 0, 0);
    v->addWidget(m_settingsHost);
    v->addStretch();
    auto *h = new QHBoxLayout;
    h->addStretch();
    auto *save = new QPushButton(tr("Save"));
    connect(save, &QPushButton::clicked, this, &MainWindow::saveSettingsPage);
    auto *undo = new QPushButton(tr("Undo changes"));
    connect(undo, &QPushButton::clicked, this, &MainWindow::fillSettingsPage);
    h->addWidget(undo);
    h->addWidget(save);
    v->addLayout(h);
    return w;
}

void MainWindow::updateAdapterPage()
{
    const QColor green(0x2e, 0xa0, 0x43), red(0xd0, 0x30, 0x30), grey(0x99, 0x99, 0x99);
    m_adDev->setText(m_drv.adapter.isEmpty() ? QStringLiteral("-") : m_drv.adapter);
    m_adPci->setText(m_drv.pciId.isEmpty() ? QStringLiteral("-")
                                           : tr("%1 (subsystem %2)").arg(m_drv.pciId, m_drv.pciSub));
    m_adDrv->setText(m_drv.ok ? m_drv.driver : tr("\\DEV\\WRND32$ not found (driver not loaded?)"));
    m_adFw->setText(m_drv.fwFile.isEmpty() ? QStringLiteral("-") : m_drv.fwFile);
    m_adMac->setText(m_drv.mac.isEmpty() ? QStringLiteral("-") : m_drv.mac);
    m_adIf->setText(m_drv.lanNum >= 0 ? QStringLiteral("lan%1 (NDIS)").arg(m_drv.lanNum) : QStringLiteral("-"));
    m_cRadio->setStatus(tr("Radio"), m_drv.ready ? tr("on") : tr("off"), m_drv.ready ? green : grey);
    m_cFw->setStatus(tr("Firmware"), m_drv.fwLoaded ? tr("loaded") : tr("not loaded"), m_drv.fwLoaded ? green : red);
    m_cIrq->setStatus(tr("Interrupts"), tr("IRQ %1, %2").arg(m_drv.irq).arg(m_drv.irqs), m_drv.irqs ? green : grey);
    m_cNdis->setStatus(tr("NDIS"), m_drv.lanNum >= 0 ? tr("bound") : tr("not bound"), m_drv.lanNum >= 0 ? green : red);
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
    if (state != m_lastState) {
        logEvent(tr("State: %1").arg(state));
        m_lastState = state;
    }

    const bool connected = m_drv.joined;
    const QString ssid = kv.value(QStringLiteral("ssid"));
    const int ch = connected ? m_drv.channel : 0;

    // session: since the link came up
    if (connected && !m_wasConnected) {
        m_connSince = QDateTime::currentDateTime();
        m_sessRx0 = m_drv.rxBytes;
        m_sessTx0 = m_drv.txBytes;
        m_sessFrRx0 = m_drv.frRx;
        m_sessFrTx0 = m_drv.frTx;
        m_peakDown = m_peakUp = 0;
    }
    m_wasConnected = connected;

    QString secShort;
    if (connected) {
        const QString km = kv.value(QStringLiteral("key_mgmt"));
        secShort = m_drv.sae || km.contains(QLatin1String("SAE")) ? QStringLiteral("WPA3-Personal")
                 : km.contains(QLatin1String("PSK")) || m_drv.rsn ? QStringLiteral("WPA2-Personal") : tr("open");
    }

    // header card
    m_ssid->setText(connected ? (ssid.isEmpty() ? tr("(connected)") : ssid) : tr("Not connected"));
    const qint64 secs = connected && m_connSince.isValid() ? m_connSince.secsTo(QDateTime::currentDateTime()) : 0;
    const QString since = QStringLiteral("%1:%2:%3").arg(secs / 3600, 2, 10, QLatin1Char('0'))
                              .arg((secs / 60) % 60, 2, 10, QLatin1Char('0')).arg(secs % 60, 2, 10, QLatin1Char('0'));
    if (connected && kv.value(QStringLiteral("wpa_state")) == QLatin1String("COMPLETED"))
        m_state->setText(QStringLiteral("<span style='color:#2e8b3a'>&#9679; <b>%1</b></span> %2")
                             .arg(tr("Connected"), tr("since %1, %2").arg(since, secShort)));
    else
        m_state->setText(QStringLiteral("<span style='color:#888'>&#9679;</span> ") + state.toHtmlEscaped());

    m_band->setText(connected ? (ch > 14 ? QStringLiteral("5 GHz") : QStringLiteral("2.4 GHz")) : QStringLiteral("-"));
    const QString width = m_drv.vht80 ? QStringLiteral("80 MHz") : m_drv.ht40 ? QStringLiteral("40 MHz")
                                                                          : QStringLiteral("20 MHz");
    m_channel->setText(!connected ? QStringLiteral("-")
                       : (m_drv.centre && m_drv.centre != ch)
                             ? tr("%1, %2 (centre %3)").arg(ch).arg(width).arg(m_drv.centre)
                             : tr("%1, %2").arg(ch).arg(width));
    if (connected) {
        const QString std = m_drv.he ? QStringLiteral("802.11ax HE") : m_drv.vht80 ? QStringLiteral("802.11ac VHT")
                                                                                 : QStringLiteral("802.11n HT");
        const int mhz = m_drv.vht80 ? 80 : m_drv.ht40 ? 40 : 20;
        m_standard->setText(tr("%1%2, %3 streams").arg(std).arg(mhz).arg(m_drv.nss));
        const bool rxba = m_drv.baSessions > 0, txba = m_drv.txbaAccepted > 0;
        m_ba->setText(rxba && txba ? tr("receiving and sending active") : rxba ? tr("receiving active")
                      : txba ? tr("sending active") : tr("not active"));
        m_ap->setText(kv.value(QStringLiteral("bssid"), m_drv.bssid));
        m_security->setText(m_drv.sae ? tr("WPA3-Personal (SAE)") : secShort);
        m_pmf->setText(m_drv.pmf ? tr("on") : tr("off"));
    } else {
        for (QLabel *l : {m_standard, m_ba, m_ap, m_security, m_pmf})
            l->setText(QStringLiteral("-"));
    }
    m_mac->setText(m_drv.mac.isEmpty() ? QStringLiteral("-") : m_drv.mac);

    // IP address of lanN (the WiFi interface), or what wpa_supplicant knows
    const QString lanName = QStringLiteral("lan%1").arg(m_drv.lanNum >= 0 ? m_drv.lanNum : 1);
    QString ip = kv.value(QStringLiteral("ip_address"));
    for (const QNetworkInterface &ni : QNetworkInterface::allInterfaces()) {
        if (ni.name() == lanName)
            for (const QNetworkAddressEntry &a : ni.addressEntries())
                if (a.ip().protocol() == QAbstractSocket::IPv4Protocol && !a.ip().isNull())
                    ip = a.ip().toString();
    }
    // Qt does not always see the OS/2 interfaces: ask "ifconfig lanN" every 5 s (N from LANNUM=)
    if (m_tick % 5 == 0 && m_ifconfig->state() == QProcess::NotRunning)
        m_ifconfig->start(findTool(QStringLiteral("ifconfig")), {lanName});
    if ((ip.isEmpty() || ip == QLatin1String("0.0.0.0")) && !m_ifIp.isEmpty())
        ip = m_ifIp;
    if (ip == QLatin1String("0.0.0.0"))
        ip.clear();
    m_ip->setText(ip.isEmpty() ? QStringLiteral("-") : ip);
    m_gw->setText(ip.isEmpty() || m_gateway.isEmpty() ? QStringLiteral("-") : m_gateway);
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
            if (n.channel == ch && n.ssid == ssid && (dbm == 0 || n.dbm > dbm))
                dbm = n.dbm;
    m_signalText->setText(dbm ? tr("%1 dBm").arg(dbm) : QStringLiteral("-"));
    const int bars = connected ? Icons::signalBars(dbm) : 0;
    m_hdrBars->setPixmap(Ui::signalBars(bars, 32));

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
    }
    m_peakDown = qMax(m_peakDown, down);
    m_peakUp = qMax(m_peakUp, up);
    auto rate = [](double kbs) {
        return kbs >= 10240 ? QString::number(kbs / 1024.0, 'f', 1) + QStringLiteral(" MB/s")
                            : QString::number(kbs, 'f', 0) + QStringLiteral(" KB/s");
    };
    const double scale = qMax(1024.0, qMax(m_peakDown, m_peakUp));
    m_downBar->setValue(int(down * 1000 / scale));
    m_upBar->setValue(int(up * 1000 / scale));
    m_downText->setText(tr("%1   peak %2").arg(rate(down), rate(m_peakDown)));
    m_upText->setText(tr("%1   peak %2").arg(rate(up), rate(m_peakUp)));
    m_gDown->setValue(down);
    m_gUp->setValue(up);

    // session and quality
    auto mb = [](quint32 b) { return QStringLiteral("%1 MB").arg(double(b) / 1048576.0, 0, 'f', 1); };
    m_dur->setText(connected ? since : QStringLiteral("-"));
    m_rxMB->setText(connected ? mb(m_drv.rxBytes - m_sessRx0) : QStringLiteral("-"));
    m_txMB->setText(connected ? mb(m_drv.txBytes - m_sessTx0) : QStringLiteral("-"));
    const quint32 frRx = connected ? m_drv.frRx - m_sessFrRx0 : 0, frTx = connected ? m_drv.frTx - m_sessFrTx0 : 0;
    m_frRx->setText(QLocale().toString(frRx));
    m_frTx->setText(QLocale().toString(frTx));
    const quint32 txTotal = m_drv.txAcked + m_drv.txNotAcked;
    m_ackErr->setText(tr("%1 of %2").arg(QLocale().toString(m_drv.txNotAcked), QLocale().toString(txTotal)));
    m_dropped->setText(QLocale().toString(m_drv.drops));
    m_irqs->setText(QLocale().toString(m_drv.irqs));
    m_driver->setText(m_drv.ok ? m_drv.driver.section(QLatin1Char(' '), 0, 1) : tr("not loaded"));
    m_tFrRx->setStatus(tr("Frames received"), QLocale().toString(frRx), QColor(0x1c, 0x4f, 0xa0));
    m_tFrTx->setStatus(tr("Frames sent"), QLocale().toString(frTx), QColor(0xe6, 0x7e, 0x22));
    m_tAck->setStatus(tr("ACK errors"), QLocale().toString(m_drv.txNotAcked),
                      m_drv.txNotAcked ? QColor(0xe8, 0xb0, 0x20) : QColor(0x2e, 0xa0, 0x43));
    m_tDrop->setStatus(tr("Dropped"), QLocale().toString(m_drv.drops),
                       m_drv.drops ? QColor(0xe8, 0xb0, 0x20) : QColor(0x2e, 0xa0, 0x43));
    updateAdapterPage();
    if (m_tick % 10 == 0) {                           // capabilities: the driver has them all; WPA3 needs our supplicant
        for (Ui::Chip *c : m_caps)
            c->setEnabledLook(m_drv.ok);
    }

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
    s.ssid = ssid;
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
        m_hdrIcon->setPixmap(Icons::wifi(qMax(iconKey, 0), connected ? QColor(0x2e, 0x8b, 0x3a) : QColor(0x90, 0x90, 0x90))
                                 .pixmap(56, 56));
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
    struct Row { QString ssid, bssid; int freq; int dbm; int ch; QString sec; bool he; };
    QList<Row> rows;
    const QString r = m_wpa->ok() ? m_wpa->request(QStringLiteral("SCAN_RESULTS"), 1000) : QString();
    const QStringList lines = r.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (int i = 1; i < lines.size(); i++) {                   // line 0 is the header
        // bssid / frequency / signal level / flags / ssid
        const QStringList f = lines[i].split(QLatin1Char('\t'));
        if (f.size() < 4)
            continue;
        const int freq = f[1].toInt();
        rows.append(Row{f.size() > 4 ? f[4] : QString(), f[0], freq, f[2].toInt(), channelOf(freq),
                        securityOf(f[3]), f[3].contains(QLatin1String("HE"))});
    }
    if (rows.isEmpty())                                        // no wpa_supplicant: the driver's scan table
        for (const DrvNet &n : m_drv.nets)
            rows.append(Row{n.ssid, QString(), n.channel > 14 ? 5000 + n.channel * 5 : 2407 + n.channel * 5,
                            n.dbm, n.channel, QString(), false});

    const QString curBssid = m_drv.joined ? m_lastBssid.toLower() : QString();
    const int keep = m_nets->currentRow();
    const QString keepB = keep >= 0 && m_nets->item(keep, 1) ? m_nets->item(keep, 1)->text() : QString();
    m_nets->setSortingEnabled(false);
    m_nets->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); i++) {
        const Row &x = rows[i];
        const bool cur = !curBssid.isEmpty() && x.bssid.toLower() == curBssid;
        auto *name = new QTableWidgetItem(Icons::wifi(Icons::signalBars(x.dbm), Icons::signalColor(x.dbm)),
                                          x.ssid.isEmpty() ? tr("(hidden)") : x.ssid);
        auto *bss = new QTableWidgetItem(x.bssid.toUpper());
        QString band = x.freq >= 5000 ? QStringLiteral("5 GHz") : QStringLiteral("2.4 GHz");
        if (x.he)
            band += QStringLiteral(" ax");
        auto *bandIt = new QTableWidgetItem(band);
        auto *chIt = new QTableWidgetItem;
        chIt->setData(Qt::DisplayRole, x.ch);
        chIt->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto *sig = new QTableWidgetItem(QIcon(Ui::signalBars(Icons::signalBars(x.dbm), 16)), QString());
        sig->setData(Qt::DisplayRole, x.dbm);                  // sorts by dBm, shows bars + dBm
        auto *sec = new QTableWidgetItem(x.sec);
        QList<QTableWidgetItem *> items = {name, bss, bandIt, chIt, sig, sec};
        for (int c = 0; c < items.size(); c++) {
            if (cur) {
                QFont f = items[c]->font();
                f.setBold(true);
                items[c]->setFont(f);
                items[c]->setBackground(QColor(0xd8, 0xe4, 0xf6));
            }
            m_nets->setItem(i, c, items[c]);
        }
        if (cur)
            name->setToolTip(tr("Connected"));
    }
    m_nets->setSortingEnabled(true);
    m_nets->sortByColumn(4, Qt::DescendingOrder);
    for (int i = 0; i < m_nets->rowCount(); i++)              // keep the selection after a refresh
        if (!keepB.isEmpty() && m_nets->item(i, 1)->text() == keepB)
            m_nets->selectRow(i);
    m_nets->resizeColumnsToContents();
    m_nets->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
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
