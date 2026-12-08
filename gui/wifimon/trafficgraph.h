// trafficgraph.h - download / upload speed over the last minutes. Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#pragma once
#include <QWidget>
#include <QVector>

class TrafficGraph : public QWidget
{
    Q_OBJECT
public:
    explicit TrafficGraph(QWidget *parent = nullptr);
    void addSample(double downKBs, double upKBs);    // one sample per second

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QVector<double> m_down, m_up;
    int m_max = 180;                                  // seconds shown
};
