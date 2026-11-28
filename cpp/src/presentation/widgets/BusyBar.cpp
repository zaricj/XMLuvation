#include "presentation/widgets/BusyBar.h"

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

#include <cmath>

namespace {
constexpr int kFrameMs = 16;          // ~60 fps while running
constexpr double kStripePeriod = 16;  // px between stripe starts
constexpr double kStripeSpeed = 0.6;  // px per frame
} // namespace

BusyBar::BusyBar(QWidget *parent) : QWidget(parent)
{
    m_timer.setInterval(kFrameMs);
    connect(&m_timer, &QTimer::timeout, this, &BusyBar::advance);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(6);
    setAttribute(Qt::WA_TransparentForMouseEvents);
}

void BusyBar::setRunning(bool running)
{
    if (running == m_running)
        return;
    m_running = running;
    setToolTip(running ? QStringLiteral("Working…") : QString());
    syncTimer();
    update();
}

void BusyBar::setTrackColor(const QColor &color)
{
    m_track = color;
    update();
}

void BusyBar::setStripeColor(const QColor &color)
{
    m_stripe = color;
    update();
}

void BusyBar::syncTimer()
{
    // Animate only while running and on screen; a hidden page costs nothing.
    if (m_running && isVisible())
        m_timer.start();
    else
        m_timer.stop();
}

void BusyBar::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    syncTimer();
}

void BusyBar::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    syncTimer();
}

void BusyBar::advance()
{
    m_offset = std::fmod(m_offset + kStripeSpeed, kStripePeriod);
    update();
}

void BusyBar::paintEvent(QPaintEvent *)
{
    if (!m_running)
        return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF r(rect());
    const double radius = r.height() / 2;
    QPainterPath clip;
    clip.addRoundedRect(r, radius, radius);
    painter.setClipPath(clip);
    painter.fillRect(r, m_track);

    const double height = r.height();
    const double half = kStripePeriod / 2;
    painter.setPen(Qt::NoPen);
    painter.setBrush(m_stripe);
    for (double x = -kStripePeriod - height + m_offset; x < r.width(); x += kStripePeriod) {
        const QPolygonF stripe{QPointF(x, height), QPointF(x + height, 0), QPointF(x + height + half, 0),
                               QPointF(x + half, height)};
        painter.drawPolygon(stripe);
    }
}
