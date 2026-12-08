// deskmon.cpp - small always-visible WiFi monitor on the desktop. Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "deskmon.h"
#include "icons.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QSettings>
#include <QScreen>
#include <QGuiApplication>
#include <algorithm>

static const QColor kBg(0x26, 0x2b, 0x31);
static const QColor kBorder(0x55, 0x60, 0x6b);
static const QColor kText(0xee, 0xf1, 0xf4);
static const QColor kSub(0xa8, 0xb2, 0xbc);
static const QColor kDown(0x4a, 0xa8, 0xf0);
static const QColor kUp(0xf0, 0x9a, 0x3e);

static QString rate(double kbs)
{
    if (kbs >= 1024)
        return QString::number(kbs / 1024.0, 'f', kbs >= 10240 ? 0 : 1) + QStringLiteral(" MB/s");
    return QString::number(kbs, 'f', 0) + QStringLiteral(" KB/s");
}

DeskMonitor::DeskMonitor(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setWindowTitle(tr("WiFi"));
    setWindowIcon(Icons::wifi());
    setFixedSize(230, 78);
    setCursor(Qt::SizeAllCursor);

    QSettings st;
    m_onTop = st.value(QStringLiteral("deskmon/ontop"), true).toBool();
    if (!m_onTop)
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint);
    QRect scr = QGuiApplication::primaryScreen()->availableGeometry();
    QPoint def(scr.right() - width() - 20, scr.top() + 20);
    QPoint pos = st.value(QStringLiteral("deskmon/pos"), def).toPoint();
    if (!scr.contains(QRect(pos, size())))
        pos = def;
    move(pos);
}

void DeskMonitor::setSnapshot(const LinkSnapshot &s)
{
    m_s = s;
    m_hist.append(s.connected ? s.down : 0);
    while (m_hist.size() > 60)
        m_hist.removeFirst();
    update();
}

void DeskMonitor::setOnTop(bool on)
{
    m_onTop = on;
    const bool vis = isVisible();
    setWindowFlags(on ? Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                      : Qt::Tool | Qt::FramelessWindowHint);
    QSettings().setValue(QStringLiteral("deskmon/ontop"), on);
    if (vis)
        show();
}

void DeskMonitor::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), kBg);
    p.setPen(QPen(kBorder, 1));
    p.drawRect(rect().adjusted(0, 0, -1, -1));

    // sparkline of the download speed, behind the text
    if (m_hist.size() > 1) {
        double top = 100;
        for (double v : m_hist) top = std::max(top, v);
        QRectF g(1, 40, width() - 2, height() - 41);
        QPainterPath path;
        path.moveTo(g.left(), g.bottom());
        for (int i = 0; i < m_hist.size(); i++) {
            double x = g.right() - double(m_hist.size() - 1 - i) * g.width() / 59.0;
            double y = g.bottom() - m_hist[i] / top * g.height();
            path.lineTo(x, y);
        }
        path.lineTo(g.right(), g.bottom());
        path.closeSubpath();
        QColor f = kDown;
        f.setAlpha(55);
        p.fillPath(path, f);
    }

    // WiFi symbol coloured by signal strength
    const int bars = m_s.connected ? Icons::signalBars(m_s.dbm) : 0;
    const QColor col = m_s.connected ? Icons::signalColor(m_s.dbm) : QColor(0x80, 0x80, 0x80);
    Icons::wifi(bars, col).paint(&p, QRect(8, 8, 32, 32));

    QFont f = font();
    f.setBold(true);
    f.setPointSize(f.pointSize() + 1);
    p.setFont(f);
    p.setPen(kText);
    QString title = !m_s.wpaOk && !m_s.connected ? tr("WiFi off")
                  : m_s.connected ? m_s.ssid : tr("Not connected");
    p.drawText(QRect(48, 6, width() - 54, 18), Qt::AlignLeft | Qt::AlignVCenter,
               p.fontMetrics().elidedText(title, Qt::ElideRight, width() - 54));

    f.setBold(false);
    f.setPointSize(f.pointSize() - 2);
    p.setFont(f);
    p.setPen(kSub);
    QString sub;
    if (m_s.connected) {
        sub = tr("%1 dBm").arg(m_s.dbm ? QString::number(m_s.dbm) : QStringLiteral("?"));
        sub += QStringLiteral("  |  ") + tr("ch %1").arg(m_s.channel);
        if (!m_s.standard.isEmpty())
            sub += QStringLiteral("  |  ") + m_s.standard;
    } else {
        sub = m_s.wpaOk ? tr("searching...") : tr("wpa_supplicant not running");
    }
    p.drawText(QRect(48, 24, width() - 54, 16), Qt::AlignLeft | Qt::AlignVCenter, sub);

    if (m_s.connected) {
        // own triangles: not every OS/2 font has the arrow characters
        auto tri = [&](double x, double y, bool down, const QColor &c) {
            QPolygonF t = down ? QPolygonF({QPointF(x, y - 4), QPointF(x + 9, y - 4), QPointF(x + 4.5, y + 4)})
                               : QPolygonF({QPointF(x, y + 4), QPointF(x + 9, y + 4), QPointF(x + 4.5, y - 4)});
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPolygon(t);
            p.setBrush(Qt::NoBrush);
        };
        tri(10, 59, true, kDown);
        p.setPen(kDown);
        p.drawText(QRect(24, 48, 95, 22), Qt::AlignLeft | Qt::AlignVCenter, rate(m_s.down));
        tri(122, 59, false, kUp);
        p.setPen(kUp);
        p.drawText(QRect(136, 48, 90, 22), Qt::AlignLeft | Qt::AlignVCenter, rate(m_s.up));
    }
}

void DeskMonitor::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragOffset = e->globalPosition().toPoint() - frameGeometry().topLeft();
    }
}

void DeskMonitor::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragging)
        move(e->globalPosition().toPoint() - m_dragOffset);
}

void DeskMonitor::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_dragging && e->button() == Qt::LeftButton) {
        m_dragging = false;
        savePos();
    }
}

void DeskMonitor::mouseDoubleClickEvent(QMouseEvent *)
{
    emit openMainWindow();
}

void DeskMonitor::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu m(this);
    QAction *open = m.addAction(Icons::wifi(), tr("Open WiFi Monitor"));
    QAction *top = m.addAction(tr("Always on top"));
    top->setCheckable(true);
    top->setChecked(m_onTop);
    m.addSeparator();
    QAction *hide = m.addAction(tr("Hide desktop monitor"));
    QAction *quit = m.addAction(tr("Exit"));
    QAction *a = m.exec(e->globalPos());
    if (a == open)
        emit openMainWindow();
    else if (a == top)
        setOnTop(!m_onTop);
    else if (a == hide) {
        QWidget::hide();
        emit hidden();
    } else if (a == quit)
        emit quitRequested();
}

void DeskMonitor::savePos()
{
    QSettings().setValue(QStringLiteral("deskmon/pos"), pos());
}
