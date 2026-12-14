// settingsdlg.cpp - settings dialog. Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "settingsdlg.h"
#include <QtWidgets>

SettingsDialog::SettingsDialog(const AppSettings &s, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Settings"));
    auto *v = new QVBoxLayout(this);

    m_manage = new QCheckBox(tr("WiFi Monitor manages the connection (instead of XWLAN)"));
    m_manage->setChecked(s.manage);
    v->addWidget(m_manage);
    auto *warn = new QLabel(tr("Switch XWLAN off (or remove the widget) when you use this: "
                               "two programs must not control wpa_supplicant at the same time."));
    warn->setWordWrap(true);
    QFont f = warn->font();
    f.setItalic(true);
    warn->setFont(f);
    v->addWidget(warn);

    auto *box = new QGroupBox(tr("Connection"));
    auto *form = new QFormLayout(box);
    m_auto = new QCheckBox(tr("Start wpa_supplicant when WiFi Monitor starts"));
    m_auto->setChecked(s.autoStart);
    form->addRow(m_auto);
    m_dhcp = new QCheckBox(tr("Get an IP address (DHCP) after connecting"));
    m_dhcp->setChecked(s.dhcp);
    form->addRow(m_dhcp);

    auto fileRow = [&](QLineEdit *&e, const QString &value, const QString &label, const QString &filter, bool save) {
        e = new QLineEdit(value);
        auto *b = new QPushButton(QStringLiteral("..."));
        b->setFixedWidth(32);
        QLineEdit *edit = e;
        connect(b, &QPushButton::clicked, this, [this, edit, filter, save] {
            QString fn = save ? QFileDialog::getSaveFileName(this, QString(), edit->text(), filter, nullptr,
                                                             QFileDialog::DontConfirmOverwrite)
                              : QFileDialog::getOpenFileName(this, QString(), edit->text(), filter);
            if (!fn.isEmpty())
                edit->setText(QDir::toNativeSeparators(fn));
        });
        auto *h = new QHBoxLayout;
        h->addWidget(e, 1);
        h->addWidget(b);
        form->addRow(label, h);
    };
    fileRow(m_supp, s.supplicant, tr("wpa_supplicant:"), tr("Programs (*.exe)"), false);
    fileRow(m_conf, s.config, tr("Profiles file:"), tr("Config files (*.conf)"), true);
    m_iface = new QLineEdit(s.iface);
    m_iface->setPlaceholderText(tr("automatic (from the driver), e.g. lan1"));
    form->addRow(tr("Interface:"), m_iface);
    m_dhcpCmd = new QLineEdit(s.dhcpCmd);
    m_dhcpCmd->setToolTip(tr("%i is replaced by the interface, e.g. lan1"));
    form->addRow(tr("DHCP command:"), m_dhcpCmd);
    m_extra = new QLineEdit(s.extraArgs);
    m_extra->setPlaceholderText(tr("optional, e.g. -dd -f C:\\wpa.log"));
    form->addRow(tr("Extra wpa_supplicant options:"), m_extra);
    m_window = new QComboBox;
    m_window->addItems({tr("no window (in the background)"), tr("minimized"), tr("normal window")});
    m_window->setCurrentIndex(qBound(0, s.suppWindow, 2));
    form->addRow(tr("wpa_supplicant window:"), m_window);
    v->addWidget(box);

    auto enable = [this](bool on) {
        for (QWidget *w : {static_cast<QWidget *>(m_auto), static_cast<QWidget *>(m_dhcp),
                           static_cast<QWidget *>(m_supp), static_cast<QWidget *>(m_conf),
                           static_cast<QWidget *>(m_iface), static_cast<QWidget *>(m_dhcpCmd),
                           static_cast<QWidget *>(m_extra), static_cast<QWidget *>(m_window)})
            w->setEnabled(on);
    };
    connect(m_manage, &QCheckBox::toggled, this, enable);
    enable(s.manage);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    m_buttons = bb;
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(bb);
    resize(560, sizeHint().height());
}

AppSettings SettingsDialog::result() const
{
    AppSettings s;
    s.manage = m_manage->isChecked();
    s.autoStart = m_auto->isChecked();
    s.dhcp = m_dhcp->isChecked();
    s.supplicant = m_supp->text().trimmed();
    s.config = m_conf->text().trimmed();
    s.iface = m_iface->text().trimmed();
    s.dhcpCmd = m_dhcpCmd->text().trimmed();
    s.extraArgs = m_extra->text().trimmed();
    s.suppWindow = m_window->currentIndex();
    return s;
}

void SettingsDialog::setEmbedded()
{
    setWindowFlags(Qt::Widget);
    if (m_buttons)
        m_buttons->hide();
}
