// trafficgraph.cpp - download / upload speed graph. Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "trafficgraph.h"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

TrafficGraph::TrafficGraph(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(360, 180);
}

void TrafficGraph::addSample(double down, double up)
{
    m_down.append(down);
    m_up.append(up);
    while (m_down.size() > m_max) {
        m_down.removeFirst();
        m_up.removeFirst();
    }
    update();
}

static double niceScale(double v)                    // 1, 2, 5 x 10^n above v
{
    double s = 100;                                   // at least 100 KB/s full scale
    while (s < v) {
        double d = std::pow(10.0, std::floor(std::log10(s)));
        double f = s / d;
        s = (f < 2 ? 2 : f < 5 ? 5 : 10) * d;
    }
    return s;
}

static QString kbs(double v)
{
    return v >= 1024 ? QString::number(v / 1024.0, 'f', 1) + QStringLiteral(" MB/s")
                     : QString::number(v, 'f', 0) + QStringLiteral(" KB/s");
}

void TrafficGraph::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    // left margin wide enough for the widest scale label, plus some air
    const int labelW = fontMetrics().horizontalAdvance(QStringLiteral("10.0 MB/s"));
    const QRect r = rect().adjusted(labelW + 22, 12, -14, -26);
    p.fillRect(rect(), palette().base());

    double top = 0;
    for (double v : m_down) top = std::max(top, v);
    for (double v : m_up) top = std::max(top, v);
    top = niceScale(top);

    // grid and scale
    p.setPen(QPen(palette().mid().color(), 1, Qt::DotLine));
    for (int i = 0; i <= 4; i++) {
        int y = r.bottom() - r.height() * i / 4;
        p.drawLine(r.left(), y, r.right(), y);
        p.setPen(palette().text().color());
        p.drawText(QRect(8, y - 9, r.left() - 16, 18), Qt::AlignRight | Qt::AlignVCenter, kbs(top * i / 4));
        p.setPen(QPen(palette().mid().color(), 1, Qt::DotLine));
    }
    p.setPen(palette().text().color());
    p.drawText(QRect(r.left(), r.bottom() + 4, r.width(), 18), Qt::AlignLeft, tr("-%1 s").arg(m_max));
    p.drawText(QRect(r.left(), r.bottom() + 4, r.width(), 18), Qt::AlignRight, tr("now"));

    auto curve = [&](const QVector<double> &v, const QColor &c, bool fill) {
        if (v.size() < 2)
            return;
        QPainterPath path;
        for (int i = 0; i < v.size(); i++) {
            double x = r.right() - double(v.size() - 1 - i) * r.width() / (m_max - 1);
            double y = r.bottom() - std::min(v[i], top) / top * r.height();
            if (i == 0) path.moveTo(x, y); else path.lineTo(x, y);
        }
        if (fill) {
            QPainterPath area = path;
            area.lineTo(r.right(), r.bottom());
            area.lineTo(r.right() - double(v.size() - 1) * r.width() / (m_max - 1), r.bottom());
            area.closeSubpath();
            QColor f = c;
            f.setAlpha(60);
            p.fillPath(area, f);
        }
        p.setPen(QPen(c, 2));
        p.drawPath(path);
    };
    curve(m_down, QColor(0x1f, 0x77, 0xb4), true);
    curve(m_up, QColor(0xe6, 0x7e, 0x22), false);

    // legend with the current values
    double d = m_down.isEmpty() ? 0 : m_down.last(), u = m_up.isEmpty() ? 0 : m_up.last();
    p.setPen(QColor(0x1f, 0x77, 0xb4));
    const int lh = fontMetrics().height() + 2;
    p.drawText(r.adjusted(16, 6, 0, 0), Qt::AlignLeft | Qt::AlignTop, tr("Download %1").arg(kbs(d)));
    p.setPen(QColor(0xe6, 0x7e, 0x22));
    p.drawText(r.adjusted(16, 6 + lh, 0, 0), Qt::AlignLeft | Qt::AlignTop, tr("Upload %1").arg(kbs(u)));
}
