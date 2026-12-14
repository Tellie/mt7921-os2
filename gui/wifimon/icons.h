// icons.h - small icons drawn with QPainter (no image files needed). Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#pragma once
#include <QIcon>
#include <QColor>

namespace Icons {
// WiFi fan with 0..4 lit bars; lit bars in 'on', the rest grey.
QIcon wifi(int bars = 4, const QColor &on = QColor(0x1f, 0x77, 0xb4));
QIcon list();       // networks
QIcon graph();      // traffic
QIcon bell();       // events
QIcon chip();       // driver
QIcon monitor();    // desktop monitor
QIcon gear();       // system settings
QPixmap logo(int size);  // the program logo: blue tile with a white WiFi fan
QIcon adapter();    // network card
QIcon folder();     // profiles
QIcon log();        // log book
QIcon tools();      // settings
QColor signalColor(int dbm);   // green / yellow-green / orange / red
int    signalBars(int dbm);    // 0..4
}
