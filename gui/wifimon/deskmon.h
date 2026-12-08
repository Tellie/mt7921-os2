// deskmon.h - small always-visible WiFi monitor on the desktop (instead of an XCenter widget).
// Drag it with the left mouse button, double-click opens the main window, right-click gives a menu.
// Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#pragma once
#include <QWidget>
#include <QVector>

struct LinkSnapshot {
    bool    wpaOk = false;
    bool    connected = false;
    QString ssid;
    QString standard;           // "WiFi 6"
    int     channel = 0;
    int     dbm = 0;
    QString ip;
    double  down = 0, up = 0;   // KB/s
};

class DeskMonitor : public QWidget
{
    Q_OBJECT
public:
    explicit DeskMonitor(QWidget *parent = nullptr);
    void setSnapshot(const LinkSnapshot &s);
    void setOnTop(bool on);
    bool onTop() const { return m_onTop; }

signals:
    void openMainWindow();
    void quitRequested();
    void hidden();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;

private:
    void savePos();

    LinkSnapshot     m_s;
    QVector<double>  m_hist;    // download history for the sparkline (60 s)
    QPoint           m_dragOffset;
    bool             m_dragging = false;
    bool             m_onTop = true;
};
