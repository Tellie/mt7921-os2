// ui.cpp - building blocks for the v0.6 look. Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "ui.h"
#include <QtWidgets>
#include <cmath>

const QColor Ui::Blue(0x1c, 0x4f, 0xa0);
const QColor Ui::BlueDark(0x12, 0x36, 0x75);

QLabel *Ui::pageTitle(const QString &text)
{
    auto *l = new QLabel(text);
    QFont f = l->font();
    f.setBold(true);
    f.setPointSize(f.pointSize() + 2);
    l->setFont(f);
    l->setStyleSheet(QStringLiteral("QLabel { color: white; padding: 4px 8px; "
                                    "background: qlineargradient(x1:0, y1:0, x2:1, y2:0, "
                                    "stop:0 #123675, stop:1 #2a64c4); }"));
    return l;
}

QLabel *Ui::valueLabel()
{
    auto *l = new QLabel(QStringLiteral("-"));
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return l;
}

Ui::Section::Section(const QString &title, QWidget *parent) : QFrame(parent)
{
    setFrameShape(QFrame::StyledPanel);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 6);
    v->setSpacing(4);
    auto *t = new QLabel(title);
    QFont f = t->font();
    f.setBold(true);
    t->setFont(f);
    t->setStyleSheet(QStringLiteral("QLabel { color: white; padding: 3px 8px; background: #1c4fa0; }"));
    v->addWidget(t);
    m_grid = new QGridLayout;
    m_grid->setContentsMargins(10, 2, 10, 2);
    m_grid->setHorizontalSpacing(18);
    m_grid->setVerticalSpacing(3);
    m_grid->setColumnStretch(1, 1);
    v->addLayout(m_grid);
    v->addStretch();
}

QLabel *Ui::Section::addRow(const QString &name)
{
    auto *v = valueLabel();
    addWidgetRow(name, v);
    return v;
}

void Ui::Section::addWidgetRow(const QString &name, QWidget *w)
{
    auto *n = new QLabel(name);
    n->setStyleSheet(QStringLiteral("QLabel { color: #404850; }"));
    m_grid->addWidget(n, m_row, 0, Qt::AlignLeft | Qt::AlignVCenter);
    m_grid->addWidget(w, m_row, 1);
    m_row++;
}

void Ui::Section::addFull(QWidget *w)
{
    m_grid->addWidget(w, m_row++, 0, 1, 2);
}

// ---------------------------------------------------------------------------------------------------

Ui::Chip::Chip(const QString &text, QWidget *parent) : QWidget(parent), m_text(text) {}

void Ui::Chip::setStatus(const QString &title, const QString &value, const QColor &dot)
{
    m_status = true;
    m_text = title;
    m_value = value;
    m_dot = dot;
    updateGeometry();
    update();
}

void Ui::Chip::setEnabledLook(bool on)
{
    m_on = on;
    update();
}

QSize Ui::Chip::sizeHint() const
{
    const QFontMetrics fm(font());
    if (m_status)
        return QSize(qMax(fm.horizontalAdvance(m_text), fm.horizontalAdvance(m_value)) + 40, fm.height() * 2 + 12);
    return QSize(fm.horizontalAdvance(m_text) + 22, fm.height() + 10);
}

void Ui::Chip::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(QColor(0xb8, 0xc0, 0xc8), 1));
    p.setBrush(m_on ? QColor(0xf4, 0xf6, 0xf8) : QColor(0xe4, 0xe4, 0xe4));
    p.drawRoundedRect(r, 4, 4);
    if (m_status) {
        p.setPen(Qt::NoPen);
        p.setBrush(m_dot);
        p.drawEllipse(QPointF(14, height() / 2.0), 6, 6);
        QFont b = font();
        b.setBold(true);
        p.setFont(b);
        p.setPen(QColor(0x20, 0x28, 0x30));
        const int lh = fontMetrics().height();
        p.drawText(QRect(28, 5, width() - 30, lh), Qt::AlignLeft | Qt::AlignVCenter, m_text);
        p.setFont(font());
        p.setPen(QColor(0x50, 0x58, 0x60));
        p.drawText(QRect(28, 5 + lh, width() - 30, lh), Qt::AlignLeft | Qt::AlignVCenter, m_value);
    } else {
        QFont b = font();
        b.setBold(true);
        p.setFont(b);
        p.setPen(m_on ? QColor(0x20, 0x28, 0x30) : QColor(0x98, 0x98, 0x98));
        p.drawText(rect(), Qt::AlignCenter, m_text);
    }
}

// ---------------------------------------------------------------------------------------------------

Ui::Gauge::Gauge(const QString &title, QWidget *parent) : QWidget(parent), m_title(title)
{
    setMinimumSize(200, 140);
}

void Ui::Gauge::setValue(double kbs)
{
    m_value = qMax(0.0, kbs);
    static const double steps[] = {1024, 2048, 5120, 10240, 20480, 51200, 102400};
    for (double s : steps) {                       // the scale only grows (peak), like a real meter range
        if (m_value <= s) { m_scale = qMax(m_scale, s); break; }
        m_scale = qMax(m_scale, s);
    }
    update();
}

void Ui::Gauge::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QFont tf = font();
    tf.setBold(true);
    tf.setPointSize(tf.pointSize() + 1);
    p.setFont(tf);
    p.setPen(QColor(0x20, 0x28, 0x30));
    const int th = p.fontMetrics().height();
    p.drawText(QRect(0, 2, width(), th), Qt::AlignHCenter, m_title);

    const double side = qMin(double(width()) - 20, (double(height()) - th - 40) * 2.0);
    const QRectF arc((width() - side) / 2.0, th + 14, side, side);
    const double pw = qMax(8.0, side / 14.0);
    auto band = [&](double from, double to, const QColor &c) {         // fractions 0..1 of the half circle
        p.setPen(QPen(c, pw, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(arc, int((180 - from * 180) * 16), int(-(to - from) * 180 * 16));
    };
    band(0, 1, QColor(0xdc, 0xdc, 0xdc));
    const double frac = qBound(0.0, m_value / m_scale, 1.0);
    if (frac > 0) {
        band(0, qMin(frac, 0.6), QColor(0x2e, 0x8b, 0x3a));
        if (frac > 0.6) band(0.6, qMin(frac, 0.85), QColor(0xe8, 0xb0, 0x20));
        if (frac > 0.85) band(0.85, frac, QColor(0xd0, 0x40, 0x30));
    }
    // ticks
    p.setPen(QPen(QColor(0x90, 0x98, 0xa0), 1));
    const QPointF c = arc.center();
    const double ro = side / 2.0 + pw / 2.0 + 2, ri = ro + 5;
    for (int i = 0; i <= 10; i++) {
        const double a = 3.14159265358979 * (1.0 - i / 10.0);
        p.drawLine(QPointF(c.x() + ro * std::cos(a), c.y() - ro * std::sin(a)),
                   QPointF(c.x() + ri * std::cos(a), c.y() - ri * std::sin(a)));
    }
    // value
    QFont vf = font();
    vf.setBold(true);
    vf.setPointSize(vf.pointSize() + 5);
    p.setFont(vf);
    const QString v = m_value >= 10240 ? QString::number(m_value / 1024.0, 'f', 1) + QStringLiteral(" MB/s")
                                       : QString::number(m_value, 'f', 0) + QStringLiteral(" KB/s");
    p.drawText(QRectF(0, c.y() - p.fontMetrics().height() - 2, width(), p.fontMetrics().height()),
               Qt::AlignHCenter | Qt::AlignBottom, v);
    p.setFont(font());
    p.setPen(QColor(0x70, 0x78, 0x80));
    const QString sc = m_scale >= 1024 ? QStringLiteral("max %1 MB/s").arg(m_scale / 1024.0, 0, 'f', 0)
                                       : QStringLiteral("max %1 KB/s").arg(m_scale, 0, 'f', 0);
    p.drawText(QRectF(0, c.y() + 2, width(), p.fontMetrics().height()), Qt::AlignHCenter, sc);
}

QPixmap Ui::signalBars(int bars, int size, const QColor &on)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const double w = size / 5.5;
    for (int i = 0; i < 4; i++) {
        const double h = size * (0.3 + 0.7 * (i + 1) / 4.0);
        QRectF r(i * (w + w / 2.0) + 1, size - h, w, h - 1);
        p.setPen(Qt::NoPen);
        p.setBrush(i < bars ? on : QColor(0xc8, 0xc8, 0xc8));
        p.drawRect(r);
    }
    return pm;
}
