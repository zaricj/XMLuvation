#pragma once
// Indeterminate progress indicator: a thin bar with diagonal stripes that move while busy
// (port of widgets/busy_bar.py). It keeps its place in the layout and paints nothing
// while idle. Colors come from the style sheet:
//
//     BusyBar { qproperty-trackColor: #2c3038; qproperty-stripeColor: #5b7cfa; }
//
// Global namespace on purpose: style sheets select on the class name "BusyBar".

#include <QColor>
#include <QTimer>
#include <QWidget>

class BusyBar : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QColor trackColor READ trackColor WRITE setTrackColor)
    Q_PROPERTY(QColor stripeColor READ stripeColor WRITE setStripeColor)
public:
    explicit BusyBar(QWidget *parent = nullptr);

    bool running() const { return m_running; }
    void setRunning(bool running);
    void start() { setRunning(true); }
    void stop() { setRunning(false); }

    QColor trackColor() const { return m_track; }
    void setTrackColor(const QColor &color);
    QColor stripeColor() const { return m_stripe; }
    void setStripeColor(const QColor &color);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void syncTimer();
    void advance();

    bool m_running = false;
    double m_offset = 0.0;
    QColor m_track{0x2c, 0x30, 0x38};
    QColor m_stripe{0x5b, 0x7c, 0xfa};
    QTimer m_timer;
};
