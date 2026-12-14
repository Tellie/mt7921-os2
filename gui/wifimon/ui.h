// ui.h - building blocks for the v0.6 look: page title, section with a blue title bar, info grid,
// status/capability chips and a speed gauge. Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#pragma once
#include <QWidget>
#include <QFrame>
#include <QLabel>
#include <QColor>

class QGridLayout;

namespace Ui {
extern const QColor Blue;        // title bars
extern const QColor BlueDark;

QLabel  *pageTitle(const QString &text);          // blue bar at the top of a page
QLabel  *valueLabel();                            // "-", selectable

// A box with a blue title bar; add rows with addRow("Band", label)
class Section : public QFrame
{
    Q_OBJECT
public:
    explicit Section(const QString &title, QWidget *parent = nullptr);
    QLabel *addRow(const QString &name);          // returns the value label
    void addWidgetRow(const QString &name, QWidget *w);
    void addFull(QWidget *w);                     // a widget over the whole width
    QGridLayout *grid() const { return m_grid; }
private:
    QGridLayout *m_grid;
    int m_row = 0;
};

// A small rounded label: "802.11ax", or a status with a coloured dot ("Radio" / "on")
class Chip : public QWidget
{
    Q_OBJECT
public:
    explicit Chip(const QString &text, QWidget *parent = nullptr);
    void setStatus(const QString &title, const QString &value, const QColor &dot);   // status style
    void setEnabledLook(bool on);                 // capability chip: grey when not available
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_text, m_value;
    QColor  m_dot;
    bool    m_status = false, m_on = true;
};

// Half-circle speed gauge (green / yellow / red zones), value in KB/s
class Gauge : public QWidget
{
    Q_OBJECT
public:
    explicit Gauge(const QString &title, QWidget *parent = nullptr);
    void setValue(double kbs);
    QSize sizeHint() const override { return QSize(260, 170); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_title;
    double  m_value = 0, m_scale = 1024;          // scale grows with the peak (1, 2, 5, 10 ... MB/s)
};

// Signal bars (0..4) as a pixmap for tables and the header
QPixmap signalBars(int bars, int size = 20, const QColor &on = QColor(0x2e, 0xa0, 0x43));
}
