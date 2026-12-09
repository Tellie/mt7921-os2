// icons.cpp - small icons drawn with QPainter (no image files needed). Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#include "icons.h"
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <functional>

namespace {
const QColor kBlue(0x1f, 0x77, 0xb4);
const QColor kOrange(0xe6, 0x7e, 0x22);
const QColor kGrey(0xb0, 0xb0, 0xb0);
const QColor kDark(0x40, 0x48, 0x50);

// draws at 32x32 and 16x16 so the icon is sharp in tabs and title bars
QIcon make(const std::function<void(QPainter &)> &draw)
{
    QIcon icon;
    for (int size : {16, 24, 32, 48}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 32.0, size / 32.0);
        draw(p);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}
}

QIcon Icons::wifi(int bars, const QColor &on)
{
    return make([=](QPainter &p) {
        const QPointF c(16, 27);
        // three arcs and a dot; bar 1 = dot, 2..4 = arcs from small to large
        for (int i = 3; i >= 1; i--) {
            double r = 6.0 + i * 6.0;
            QPen pen(bars > i ? on : kGrey, 3.6, Qt::SolidLine, Qt::RoundCap);
            p.setPen(pen);
            p.drawArc(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), 45 * 16, 90 * 16);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(bars > 0 ? on : kGrey);
        p.drawEllipse(c, 3.4, 3.4);
    });
}

QIcon Icons::list()
{
    return make([](QPainter &p) {
        for (int i = 0; i < 4; i++) {
            int y = 6 + i * 7;
            p.setPen(Qt::NoPen);
            p.setBrush(kBlue);
            p.drawEllipse(QPointF(6, y + 1.5), 2.5, 2.5);
            p.setBrush(kDark);
            p.drawRoundedRect(QRectF(11, y, 18, 3.4), 1.5, 1.5);
        }
    });
}

QIcon Icons::graph()
{
    return make([](QPainter &p) {
        p.setPen(QPen(kDark, 2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(4, 4, 4, 28);
        p.drawLine(4, 28, 29, 28);
        QPainterPath down;
        down.moveTo(5, 24);
        down.lineTo(11, 17);
        down.lineTo(16, 20);
        down.lineTo(22, 9);
        down.lineTo(28, 12);
        QPainterPath area = down;
        area.lineTo(28, 27);
        area.lineTo(5, 27);
        area.closeSubpath();
        QColor f = kBlue;
        f.setAlpha(80);
        p.fillPath(area, f);
        p.setPen(QPen(kBlue, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(down);
        p.setPen(QPen(kOrange, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF({QPointF(5, 26), QPointF(12, 24), QPointF(18, 25), QPointF(28, 21)}));
    });
}

QIcon Icons::bell()
{
    return make([](QPainter &p) {
        QPainterPath b;
        b.moveTo(16, 4);
        b.cubicTo(8, 4, 8, 12, 8, 17);
        b.lineTo(5, 23);
        b.lineTo(27, 23);
        b.lineTo(24, 17);
        b.cubicTo(24, 12, 24, 4, 16, 4);
        p.setPen(QPen(kDark, 1.5));
        p.setBrush(QColor(0xf2, 0xc0, 0x3c));
        p.drawPath(b);
        p.setBrush(kDark);
        p.drawEllipse(QPointF(16, 26), 3, 3);
    });
}

QIcon Icons::chip()
{
    return make([](QPainter &p) {
        p.setPen(QPen(kDark, 2));
        for (int i = 0; i < 4; i++) {
            int x = 10 + i * 4;
            p.drawLine(x, 3, x, 8);
            p.drawLine(x, 24, x, 29);
            p.drawLine(3, x, 8, x);
            p.drawLine(24, x, 29, x);
        }
        p.setBrush(kDark);
        p.drawRoundedRect(QRectF(7, 7, 18, 18), 3, 3);
        p.setPen(Qt::NoPen);
        p.setBrush(kBlue);
        p.drawRoundedRect(QRectF(11, 11, 10, 10), 2, 2);
    });
}

QIcon Icons::monitor()
{
    return make([](QPainter &p) {
        p.setPen(QPen(kDark, 2));
        p.setBrush(QColor(0x2b, 0x30, 0x36));
        p.drawRoundedRect(QRectF(3, 7, 26, 18), 3, 3);
        p.setPen(QPen(QColor(0x4c, 0xd1, 0x37), 2, Qt::SolidLine, Qt::RoundCap));
        p.drawPolyline(QPolygonF({QPointF(7, 20), QPointF(12, 15), QPointF(16, 18), QPointF(21, 11), QPointF(25, 13)}));
    });
}

QIcon Icons::gear()
{
    return make([](QPainter &p) {
        p.translate(16, 16);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x60, 0x6a, 0x74));
        for (int i = 0; i < 8; i++) {                  // teeth
            p.drawRoundedRect(QRectF(-3.2, -15, 6.4, 8), 1.2, 1.2);
            p.rotate(45);
        }
        p.drawEllipse(QPointF(0, 0), 10.5, 10.5);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(0, 0), 4.2, 4.2);
    });
}

QColor Icons::signalColor(int dbm)
{
    if (dbm == 0) return kGrey;
    if (dbm >= -60) return QColor(0x2e, 0xa0, 0x43);
    if (dbm >= -67) return QColor(0x8a, 0xb8, 0x20);
    if (dbm >= -75) return kOrange;
    return QColor(0xd0, 0x30, 0x30);
}

int Icons::signalBars(int dbm)
{
    if (dbm == 0) return 0;
    if (dbm >= -60) return 4;
    if (dbm >= -67) return 3;
    if (dbm >= -75) return 2;
    return 1;
}
