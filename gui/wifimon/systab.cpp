// systab.cpp - "System" tab: PROTOCOL.INI and the TCP/IP settings (inetcfg). Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "systab.h"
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
    m_inet = textView();
    m_tabs->addTab(m_proto, QStringLiteral("PROTOCOL.INI"));
    m_tabs->addTab(m_inet, tr("TCP/IP (inetcfg)"));
    v->addWidget(m_tabs);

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

void SystemTab::loadInetcfg()
{
    m_inet->setPlainText(tr("Running inetcfg..."));
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::finished, this, [this, p] {
        QString out = QString::fromLocal8Bit(p->readAll()).trimmed();
        if (out.isEmpty())
            out = tr("No output from \"inetcfg -g all\" (is \\MPTN\\BIN in PATH?)");
        m_inet->setPlainText(out);
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError) {
        m_inet->setPlainText(tr("Cannot start inetcfg: %1").arg(p->errorString()));
        p->deleteLater();
    });
    p->start(QStringLiteral("inetcfg"), {QStringLiteral("-g"), QStringLiteral("all")});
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
        f.write((proto ? m_proto : m_inet)->toPlainText().toLocal8Bit());
}
