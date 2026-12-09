// systab.cpp - "System" tab: PROTOCOL.INI and the TCP/IP settings (inetcfg). Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "systab.h"
#include "tools.h"
#include <QtWidgets>

char bootDriveLetter();     // bootdrive.cpp

static QPlainTextEdit *textView()
{
    auto *t = new QPlainTextEdit;
    t->setReadOnly(true);
    t->setLineWrapMode(QPlainTextEdit::NoWrap);
    t->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    return t;
}

SystemTab::SystemTab(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    m_tabs = new QTabWidget;
    m_proto = textView();
    m_inet = new QTableWidget(0, 6);
    m_inet->setHorizontalHeaderLabels({tr("Parameter"), tr("Current"), tr("Default"), tr("Minimum"),
                                       tr("Maximum"), tr("Description")});
    m_inet->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    m_inet->verticalHeader()->hide();
    m_inet->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_inet->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_inet->setAlternatingRowColors(true);
    m_tabs->addTab(m_proto, QStringLiteral("PROTOCOL.INI"));
    m_tabs->addTab(m_inet, tr("TCP/IP (inetcfg)"));
    v->addWidget(m_tabs);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int i) {
        if (i == 0)
            m_info->setText(QStringLiteral("%1:\\IBMCOM\\PROTOCOL.INI").arg(QChar(bootDriveLetter())));
        else if (!m_inetFile.isEmpty())
            m_info->setText(tr("%1  -  bold = not default, * = set in STARTUP.CMD").arg(m_inetFile));
    });

    auto *h = new QHBoxLayout;
    m_info = new QLabel;
    h->addWidget(m_info, 1);
    auto *re = new QPushButton(tr("Refresh"));
    connect(re, &QPushButton::clicked, this, &SystemTab::reload);
    h->addWidget(re);
    auto *save = new QPushButton(tr("Save as..."));
    connect(save, &QPushButton::clicked, this, &SystemTab::saveCurrent);
    h->addWidget(save);
    v->addLayout(h);
}

void SystemTab::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (!m_loaded)                 // only read when the tab is first opened
        reload();
}

void SystemTab::reload()
{
    m_loaded = true;
    loadProtocolIni();
    loadInetcfg();
}

void SystemTab::loadProtocolIni()
{
    const QString fn = QStringLiteral("%1:\\IBMCOM\\PROTOCOL.INI").arg(QChar(bootDriveLetter()));
    QFile f(fn);
    if (!f.open(QIODevice::ReadOnly)) {
        m_proto->setPlainText(tr("Cannot open %1").arg(fn));
        return;
    }
    m_proto->setPlainText(QString::fromLatin1(f.readAll()));
    m_info->setText(fn);

    // bold section headers, and jump to the MT7921 section
    QTextDocument *doc = m_proto->document();
    QTextCharFormat bold;
    bold.setFontWeight(QFont::Bold);
    QTextCharFormat ours;
    ours.setFontWeight(QFont::Bold);
    ours.setForeground(QColor(0x1f, 0x77, 0xb4));
    QTextCursor mt;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QString t = b.text().trimmed();
        if (!t.startsWith(QLatin1Char('[')))
            continue;
        QTextCursor c(b);
        c.select(QTextCursor::LineUnderCursor);
        const bool isOurs = t.contains(QLatin1String("MT7921"), Qt::CaseInsensitive);
        c.mergeCharFormat(isOurs ? ours : bold);
        if (isOurs && mt.isNull())
            mt = QTextCursor(b);
    }
    if (!mt.isNull()) {
        m_proto->setTextCursor(mt);
        m_proto->centerCursor();
    }
}

QStringList SystemTab::startupInetcfg() const
{
    QStringList names;
    QFile f(QStringLiteral("%1:\\STARTUP.CMD").arg(QChar(bootDriveLetter())));
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QRegularExpression re(QStringLiteral("^\\s*inetcfg\\s+-s\\s+(\\w+)"),
                                    QRegularExpression::CaseInsensitiveOption);
        for (const QString &l : QString::fromLatin1(f.readAll()).split(QLatin1Char('\n'))) {
            QRegularExpressionMatch m = re.match(l);
            if (m.hasMatch())
                names << m.captured(1).toLower();
        }
    }
    return names;
}

void SystemTab::loadInetcfg()
{
    // "inetcfg -g all" writes x:\MPTN\ETC\INETCFG.INI with the current values; we then read that file
    m_inetFile = QStringLiteral("%1:\\MPTN\\ETC\\INETCFG.INI").arg(QChar(bootDriveLetter()));
    m_inet->setRowCount(0);
    // INETCFG.INI is applied at boot (B4TCP.CMD: "inetcfg -set all"), so keep the user's file:
    // save it now and put it back after we have read the fresh one
    QByteArray original;
    bool hadOriginal = false;
    {
        QFile o(m_inetFile);
        if (o.open(QIODevice::ReadOnly)) {
            original = o.readAll();
            hadOriginal = true;
        }
    }
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::finished, this, [this, p, original, hadOriginal] {
        p->deleteLater();
        QFile f(m_inetFile);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            m_inetText = tr("Cannot open %1").arg(m_inetFile);
            m_info->setText(m_inetText);
            return;
        }
        m_inetText = QString::fromLatin1(f.readAll());
        f.close();
        if (hadOriginal) {                             // restore the user's INETCFG.INI
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                f.write(original);
        } else {
            f.remove();
        }
        const QStringList fromStartup = startupInetcfg();
        int row = 0;
        for (const QString &line : m_inetText.split(QLatin1Char('\n'))) {
            if (line.trimmed().isEmpty() || line.trimmed().startsWith(QLatin1Char('#')))
                continue;
            // name current default minimum maximum description...
            QStringList w = line.simplified().split(QLatin1Char(' '));
            if (w.size() < 5)
                continue;
            const QString desc = w.mid(5).join(QLatin1Char(' '));
            m_inet->insertRow(row);
            for (int c = 0; c < 5; c++)
                m_inet->setItem(row, c, new QTableWidgetItem(w[c]));
            m_inet->setItem(row, 5, new QTableWidgetItem(desc));
            for (int c = 1; c < 5; c++)
                m_inet->item(row, c)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            const bool changed = w[1] != w[2];
            const bool startup = fromStartup.contains(w[0].toLower());
            if (changed || startup) {
                QFont bf = m_inet->font();
                bf.setBold(true);
                for (int c = 0; c < 6; c++)
                    m_inet->item(row, c)->setFont(bf);
                m_inet->item(row, 1)->setForeground(QColor(0x1f, 0x77, 0xb4));
                QString tip;
                if (changed)
                    tip = tr("Differs from the default (%1)").arg(w[2]);
                if (startup)
                    tip += (tip.isEmpty() ? QString() : QStringLiteral("\n")) + tr("Set in STARTUP.CMD");
                for (int c = 0; c < 6; c++)
                    m_inet->item(row, c)->setToolTip(tip);
            }
            if (startup)
                m_inet->item(row, 0)->setText(w[0] + QStringLiteral(" *"));
            row++;
        }
        m_inet->resizeColumnsToContents();
        m_inet->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
        if (m_tabs->currentIndex() == 1)
            m_info->setText(tr("%1  -  bold = not default, * = set in STARTUP.CMD").arg(m_inetFile));
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_info->setText(tr("Cannot start inetcfg: %1").arg(p->errorString()));
            p->deleteLater();
        }
    });
    p->start(findTool(QStringLiteral("inetcfg")), {QStringLiteral("-g"), QStringLiteral("all")});
}

void SystemTab::saveCurrent()
{
    const bool proto = m_tabs->currentIndex() == 0;
    QString fn = QFileDialog::getSaveFileName(this, tr("Save as"),
                     proto ? QStringLiteral("C:/protocol.txt") : QStringLiteral("C:/inetcfg.txt"),
                     tr("Text files (*.txt)"));
    if (fn.isEmpty())
        return;
    QFile f(fn);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text))
        f.write((proto ? m_proto->toPlainText() : m_inetText).toLocal8Bit());
}
