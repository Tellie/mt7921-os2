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

QPixmap Icons::logo(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 64.0, size / 64.0);
    QLinearGradient g(0, 0, 0, 64);
    g.setColorAt(0, QColor(0x2b, 0x8c, 0xe6));
    g.setColorAt(1, QColor(0x10, 0x4a, 0x9a));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRoundedRect(QRectF(2, 2, 60, 60), 13, 13);
    p.setBrush(QColor(255, 255, 255, 40));
    p.drawEllipse(QRectF(-14, -40, 92, 70));
    const QPointF c(32, 40);
    for (int i = 1; i <= 3; i++) {
        double r = 6.0 + i * 8.0;
        p.setPen(QPen(Qt::white, 5.5, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), 45 * 16, 90 * 16);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(c, 4.5, 4.5);
    p.setPen(QPen(QColor(0x6c, 0xe0, 0x4a), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(QPolygonF({QPointF(10, 56), QPointF(20, 52), QPointF(27, 54), QPointF(36, 49),
                              QPointF(44, 51), QPointF(54, 46)}));
    return pm;
}

QIcon Icons::adapter()
{
    return make([](QPainter &p) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x2e, 0x8b, 0x3a));
        p.drawRoundedRect(QRectF(3, 8, 26, 15), 2, 2);
        p.setBrush(QColor(0xd4, 0xa0, 0x20));
        for (int i = 0; i < 6; i++)
            p.drawRect(QRectF(7 + i * 3.5, 23, 2, 3));
        p.setBrush(kDark);
        p.drawRect(QRectF(6, 11, 5, 4));
        p.drawRect(QRectF(6, 16, 5, 4));
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(21, 15.5), 5, 5);
        p.setBrush(QColor(0x2e, 0x8b, 0x3a));
        p.drawEllipse(QPointF(21, 15.5), 3, 3);
    });
}

QIcon Icons::folder()
{
    return make([](QPainter &p) {
        p.setPen(QPen(QColor(0xb0, 0x80, 0x10), 1));
        p.setBrush(QColor(0xf2, 0xb8, 0x3c));
        p.drawRoundedRect(QRectF(3, 8, 11, 5), 1.5, 1.5);
        p.drawRoundedRect(QRectF(3, 11, 26, 16), 2, 2);
    });
}

QIcon Icons::log()
{
    return make([](QPainter &p) {
        p.setPen(QPen(QColor(0x80, 0x88, 0x90), 1.2));
        p.setBrush(Qt::white);
        p.drawRect(QRectF(7, 3, 18, 26));
        p.setPen(QPen(QColor(0x60, 0x68, 0x70), 1.6));
        for (int i = 0; i < 5; i++)
            p.drawLine(QPointF(10, 8 + i * 4.5), QPointF(22, 8 + i * 4.5));
    });
}

QIcon Icons::tools()
{
    return make([](QPainter &p) {
        p.setPen(QPen(QColor(0xc0, 0x30, 0x30), 3.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(7, 25), QPointF(25, 7));
        p.setPen(QPen(kDark, 3.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(7, 7), QPointF(25, 25));
        p.setPen(Qt::NoPen);
        p.setBrush(kDark);
        p.drawEllipse(QPointF(7, 7), 4, 4);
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
