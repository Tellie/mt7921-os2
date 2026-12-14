// connmgr.cpp - phase 2: WiFi Monitor manages the connection itself (instead of XWLAN):
// starts wpa_supplicant with its own profiles file, connects to networks, runs DHCP.
// Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "mainwindow.h"
#include "wpactrl.h"
#include "tools.h"
#include "icons.h"
#include "settingsdlg.h"
#include <QtWidgets>

QString MainWindow::ifaceName() const
{
    if (!m_set.iface.isEmpty())
        return m_set.iface;
    return QStringLiteral("lan%1").arg(m_drv.lanNum >= 0 ? m_drv.lanNum : 1);
}

bool MainWindow::ensureConfigFile()
{
    QFile f(m_set.config);
    if (f.exists())
        return true;
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        logEvent(tr("Cannot create the profiles file %1").arg(m_set.config));
        return false;
    }
    f.write("# WiFi Monitor (mt7921-os2) - wpa_supplicant profiles. Written by WiFi Monitor.\n"
            "ctrl_interface=dummy\n"
            "update_config=1\n"
            "ap_scan=2\n");
    logEvent(tr("Profiles file %1 created").arg(m_set.config));
    return true;
}

void MainWindow::startSupplicant()
{
    if (m_wpa->request(QStringLiteral("PING"), 300).startsWith(QLatin1String("PONG"))) {
        logEvent(tr("wpa_supplicant is already running"));
        return;
    }
    if (!ensureConfigFile())
        return;
    QStringList args = {QStringLiteral("-i"), ifaceName(), QStringLiteral("-c"), m_set.config,
                        QStringLiteral("-C"), QStringLiteral("dummy")};
    if (!m_set.extraArgs.isEmpty())
        args += QProcess::splitCommand(m_set.extraArgs);
    const QString dir = QFileInfo(m_set.supplicant).absolutePath();
    // window: 0 = none (DETACH), 1 = minimized (START /MIN), 2 = normal
    QString prog = m_set.supplicant;
    QStringList pargs = args;
    if (m_set.suppWindow != 2) {
        QString comspec = QString::fromLocal8Bit(qgetenv("COMSPEC"));
        if (comspec.isEmpty())
            comspec = QStringLiteral("cmd.exe");
        pargs = QStringList{QStringLiteral("/c")}
              + (m_set.suppWindow == 0 ? QStringList{QStringLiteral("detach")}
                                       : QStringList{QStringLiteral("start"), QStringLiteral("/min"), QStringLiteral("/win")})
              + QStringList{m_set.supplicant} + args;
        prog = comspec;
    }
    qint64 pid = 0;
    if (QProcess::startDetached(prog, pargs, dir, &pid))
        logEvent(tr("wpa_supplicant started (%1 %2)").arg(m_set.supplicant, args.join(QLatin1Char(' '))));
    else
        logEvent(tr("Cannot start %1").arg(m_set.supplicant));
    m_tick = 0;                                 // ask STATUS again right away
}

void MainWindow::stopSupplicant()
{
    m_wpa->request(QStringLiteral("TERMINATE"), 1000);
    logEvent(tr("wpa_supplicant stopped"));
}

void MainWindow::runDhcp()
{
    // One dhclient at a time: a second one on the same interface resets the address of the first and the link
    // drops. dhclient runs as our child (no window); its output goes to the Events tab.
    if (m_dhcp && m_dhcp->state() != QProcess::NotRunning)
        return;
    if (m_dhcpWindowed && m_dhcpClock.isValid())
        return;                                 // runs in its own window: we cannot see it, never start a 2nd
    if (m_dhcpClock.isValid() && m_dhcpClock.elapsed() < 30000)
        return;
    QString cmd = m_set.dhcpCmd;
    cmd.replace(QLatin1String("%i"), ifaceName());
    QStringList parts = QProcess::splitCommand(cmd);
    if (parts.isEmpty())
        return;
    QString prog = parts.takeFirst();
    if (!prog.contains(QLatin1Char('\\')) && !prog.contains(QLatin1Char('/')))
        prog = findTool(prog);
    if (!m_dhcp) {
        m_dhcp = new QProcess(this);
        m_dhcp->setProcessChannelMode(QProcess::MergedChannels);
        connect(m_dhcp, &QProcess::readyRead, this, [this] {
            static const QRegularExpression ansi(QStringLiteral("\\x1b?\\[[0-9;]*m"));
            static const QRegularExpression junk(QStringLiteral("^[\\s|#_=+\\-\\x{2500}-\\x{257F}]*$"));
            while (m_dhcp->canReadLine()) {
                QString l = QString::fromLocal8Bit(m_dhcp->readLine());
                l.remove(ansi);
                l = l.trimmed();
                if (l.startsWith(QLatin1Char('|')) || l.endsWith(QLatin1Char('|')))   // text box around a message
                    l = l.remove(QLatin1Char('|')).trimmed();
                if (!l.isEmpty() && !junk.match(l).hasMatch())
                    logEvent(QStringLiteral("dhclient: ") + l);
                static const QRegularExpression gw(QStringLiteral("route add default (\\d+\\.\\d+\\.\\d+\\.\\d+)"));
                const QRegularExpressionMatch g = gw.match(l);
                if (g.hasMatch())
                    m_gateway = g.captured(1);
            }
        });
        connect(m_dhcp, &QProcess::finished, this, [this](int code) {
            const QString rest = QString::fromLocal8Bit(m_dhcp->readAll()).trimmed();
            if (!rest.isEmpty())
                logEvent(QStringLiteral("dhclient: ") + rest);
            logEvent(code == 0 ? tr("dhclient finished (address set)") : tr("dhclient stopped with error %1").arg(code));
            // dhclient that needs a text window (VIO) stops at once without one: run it in a minimized window
            if (code != 0 && m_dhcpClock.isValid() && m_dhcpClock.elapsed() < 5000 && m_lastIp.isEmpty()) {
                QString comspec = QString::fromLocal8Bit(qgetenv("COMSPEC"));
                if (comspec.isEmpty())
                    comspec = QStringLiteral("cmd.exe");
                const QStringList a = QStringList{QStringLiteral("/c"), QStringLiteral("start"), QStringLiteral("/min"),
                                                  QStringLiteral("/win"), m_dhcp->program()} + m_dhcp->arguments();
                if (QProcess::startDetached(comspec, a)) {
                    m_dhcpWindowed = true;
                    logEvent(tr("dhclient started in its own (minimized) window"));
                }
            }
        });
    }
    m_dhcpClock.start();                        // also after a failure: try again in 60 s, not every second
    m_dhcp->start(prog, parts);
    if (m_dhcp->waitForStarted(3000))
        logEvent(tr("DHCP started (%1)").arg(cmd));
    else
        logEvent(tr("Cannot start the DHCP command %1 (%2). Put the full path in File > Settings.").arg(cmd, prog));
}

void MainWindow::restartDhcp()
{
    m_dhcpWindowed = false;
    if (m_dhcp && m_dhcp->state() != QProcess::NotRunning) {
        m_dhcp->kill();
        m_dhcp->waitForFinished(2000);
    }
    m_dhcpClock.invalidate();
    runDhcp();
}

void MainWindow::openSettings()
{
    showPage(m_settingsPage);
}

void MainWindow::fillSettingsPage()
{
    delete m_settingsDlg;
    m_settingsDlg = new SettingsDialog(m_set, m_settingsHost);
    m_settingsDlg->setEmbedded();
    m_settingsHost->layout()->addWidget(m_settingsDlg);
    m_settingsDlg->show();
}

void MainWindow::saveSettingsPage()
{
    if (!m_settingsDlg)
        return;
    const bool wasManaged = m_set.manage;
    m_set = m_settingsDlg->result();
    m_set.save();
    logEvent(tr("Settings saved"));
    applyManageMode();
    if (m_set.manage && !wasManaged) {
        logEvent(tr("WiFi Monitor now manages the connection"));
        if (m_set.autoStart && !m_wpa->ok())
            startSupplicant();
    }
}

void MainWindow::applyManageMode()
{
    for (QAction *a : m_manageActions)
        a->setEnabled(m_set.manage);
    m_connectBtn->setEnabled(m_set.manage);
    m_profilesTabWidget->setEnabled(m_set.manage);
    m_profilesHint->setVisible(!m_set.manage);
}

QWidget *MainWindow::buildProfilesTab()
{
    auto *outer = new QWidget;
    auto *ov = new QVBoxLayout(outer);
    m_profilesHint = new QLabel(tr("Profiles are available when WiFi Monitor manages the connection "
                                   "(File > Settings). Until then XWLAN keeps its own profiles."));
    m_profilesHint->setWordWrap(true);
    ov->addWidget(m_profilesHint);

    m_profilesTabWidget = new QWidget;
    auto *v = new QVBoxLayout(m_profilesTabWidget);
    v->setContentsMargins(0, 0, 0, 0);
    m_profiles = new QTableWidget(0, 2);
    m_profiles->setHorizontalHeaderLabels({tr("Network"), tr("Status")});
    m_profiles->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_profiles->verticalHeader()->hide();
    m_profiles->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_profiles->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_profiles->setSelectionMode(QAbstractItemView::SingleSelection);
    v->addWidget(m_profiles);
    auto *h = new QHBoxLayout;
    auto *con = new QPushButton(Icons::wifi(), tr("Connect"));
    auto *dis = new QPushButton(tr("Disconnect"));
    auto *del = new QPushButton(tr("Forget"));
    h->addWidget(con);
    h->addWidget(dis);
    h->addStretch();
    h->addWidget(del);
    v->addLayout(h);
    ov->addWidget(m_profilesTabWidget, 1);

    auto selectedId = [this]() -> QString {
        int r = m_profiles->currentRow();
        return r < 0 ? QString() : m_profiles->item(r, 0)->data(Qt::UserRole).toString();
    };
    connect(con, &QPushButton::clicked, this, [this, selectedId] {
        const QString id = selectedId();
        if (id.isEmpty())
            return;
        m_wpa->request(QStringLiteral("SELECT_NETWORK ") + id);
        m_wpa->request(QStringLiteral("REASSOCIATE"));
        logEvent(tr("Connecting to %1").arg(m_profiles->item(m_profiles->currentRow(), 0)->text()));
        QTimer::singleShot(1000, this, &MainWindow::refreshProfiles);
    });
    connect(m_profiles, &QTableWidget::cellDoubleClicked, con, &QPushButton::click);
    connect(dis, &QPushButton::clicked, this, [this] {
        m_wpa->request(QStringLiteral("DISCONNECT"));
        logEvent(tr("Disconnected by the user"));
        QTimer::singleShot(1000, this, &MainWindow::refreshProfiles);
    });
    connect(del, &QPushButton::clicked, this, [this, selectedId] {
        const QString id = selectedId();
        if (id.isEmpty())
            return;
        const QString name = m_profiles->item(m_profiles->currentRow(), 0)->text();
        if (QMessageBox::question(this, tr("Forget network"), tr("Forget %1 and its password?").arg(name))
            != QMessageBox::Yes)
            return;
        m_wpa->request(QStringLiteral("REMOVE_NETWORK ") + id);
        m_wpa->request(QStringLiteral("SAVE_CONFIG"));
        logEvent(tr("Profile %1 removed").arg(name));
        refreshProfiles();
    });
    return outer;
}

void MainWindow::refreshProfiles()
{
    if (!m_set.manage || !m_wpa->ok())
        return;
    const QString r = m_wpa->request(QStringLiteral("LIST_NETWORKS"), 1000);
    const QStringList lines = r.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    const QString keep = m_profiles->currentRow() >= 0 ? m_profiles->item(m_profiles->currentRow(), 0)->text()
                                                       : QString();
    m_profiles->setRowCount(0);
    for (int i = 1; i < lines.size(); i++) {           // line 0: "network id / ssid / bssid / flags"
        const QStringList f = lines[i].split(QLatin1Char('\t'));
        if (f.size() < 2)
            continue;
        const QString flags = f.size() > 3 ? f[3] : QString();
        QString status = flags.contains(QLatin1String("CURRENT")) ? tr("connected")
                       : flags.contains(QLatin1String("DISABLED")) ? tr("off") : tr("saved");
        int row = m_profiles->rowCount();
        m_profiles->insertRow(row);
        auto *name = new QTableWidgetItem(f[1]);
        name->setData(Qt::UserRole, f[0]);
        if (flags.contains(QLatin1String("CURRENT"))) {
            name->setIcon(Icons::wifi());
            QFont b = name->font();
            b.setBold(true);
            name->setFont(b);
        }
        m_profiles->setItem(row, 0, name);
        m_profiles->setItem(row, 1, new QTableWidgetItem(status));
        if (f[1] == keep)
            m_profiles->selectRow(row);
    }
}

// Networks tab: "Connect..." on the selected network. Makes (or updates) a profile and connects.
void MainWindow::connectToSelected()
{
    if (!m_set.manage)
        return;
    const int r = m_nets->currentRow();
    if (r < 0) {
        QMessageBox::information(this, tr("Connect"), tr("Select a network first."));
        return;
    }
    const QString ssid = m_nets->item(r, 0)->text();
    const QString sec = m_nets->item(r, 5) ? m_nets->item(r, 5)->text() : QString();
    const bool open = sec == tr("Open");
    const bool saeOnly = sec == tr("WPA3");
    if (!m_wpa->ok()) {
        QMessageBox::warning(this, tr("Connect"), tr("wpa_supplicant is not running. Start it via the "
                                                    "Connection menu."));
        return;
    }

    // existing profile with this SSID?
    QString id;
    const QStringList lines = m_wpa->request(QStringLiteral("LIST_NETWORKS"), 1000)
                                  .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (int i = 1; i < lines.size(); i++) {
        const QStringList f = lines[i].split(QLatin1Char('\t'));
        if (f.size() >= 2 && f[1] == ssid)
            id = f[0];
    }

    QString pass;
    if (!open) {
        bool ok = false;
        pass = QInputDialog::getText(this, tr("Connect to %1").arg(ssid),
                                     id.isEmpty() ? tr("Password for %1:").arg(ssid)
                                                  : tr("Password for %1 (empty = keep the saved one):").arg(ssid),
                                     QLineEdit::Password, QString(), &ok);
        if (!ok)
            return;
        if (id.isEmpty() && pass.size() < 8) {
            QMessageBox::warning(this, tr("Connect"), tr("A WPA password has at least 8 characters."));
            return;
        }
    }

    auto set = [this](const QString &nid, const QString &k, const QString &v) {
        return m_wpa->request(QStringLiteral("SET_NETWORK %1 %2 %3").arg(nid, k, v)).startsWith(QLatin1String("OK"));
    };
    if (id.isEmpty()) {
        id = m_wpa->request(QStringLiteral("ADD_NETWORK")).trimmed();
        bool num = false;
        id.toInt(&num);
        if (!num) {
            logEvent(tr("ADD_NETWORK failed: %1").arg(id));
            return;
        }
        set(id, QStringLiteral("ssid"), QString::fromLatin1(ssid.toUtf8().toHex()));
        if (open) {
            set(id, QStringLiteral("key_mgmt"), QStringLiteral("NONE"));
        } else if (saeOnly) {
            set(id, QStringLiteral("key_mgmt"), QStringLiteral("SAE"));
            set(id, QStringLiteral("ieee80211w"), QStringLiteral("2"));
            set(id, QStringLiteral("proto"), QStringLiteral("RSN"));
            set(id, QStringLiteral("pairwise"), QStringLiteral("CCMP"));
            set(id, QStringLiteral("group"), QStringLiteral("CCMP"));
        } else {
            // WPA2-PSK; our patched wpa_supplicant adds SAE (WPA3) itself when the AP offers it
            set(id, QStringLiteral("key_mgmt"), QStringLiteral("WPA-PSK"));
            set(id, QStringLiteral("proto"), QStringLiteral("RSN WPA"));
            set(id, QStringLiteral("pairwise"), QStringLiteral("CCMP TKIP"));
            set(id, QStringLiteral("group"), QStringLiteral("CCMP TKIP"));
        }
    }
    if (!pass.isEmpty()) {
        const QString key = saeOnly ? QStringLiteral("sae_password") : QStringLiteral("psk");
        if (!set(id, key, QLatin1Char('"') + pass + QLatin1Char('"')))
            logEvent(tr("The password was not accepted by wpa_supplicant"));
    }
    m_wpa->request(QStringLiteral("ENABLE_NETWORK ") + id);
    const QString saved = m_wpa->request(QStringLiteral("SAVE_CONFIG"));
    if (!saved.startsWith(QLatin1String("OK")))
        logEvent(tr("Could not save the profile (is wpa_supplicant started with -c %1?)").arg(m_set.config));
    m_wpa->request(QStringLiteral("SELECT_NETWORK ") + id);
    m_wpa->request(QStringLiteral("REASSOCIATE"));
    logEvent(tr("Connecting to %1").arg(ssid));
    refreshProfiles();
}
