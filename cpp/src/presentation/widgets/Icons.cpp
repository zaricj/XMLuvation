#include "presentation/widgets/Icons.h"

#include <QGuiApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPixmap>

#include <algorithm>
#include <functional>

namespace xmluvation::icons {

namespace {

QIcon::Mode steadyMode(QIcon::Mode mode)
{
    return mode == QIcon::Disabled ? QIcon::Disabled : QIcon::Normal;
}

class SteadyIconEngine final : public QIconEngine {
public:
    explicit SteadyIconEngine(QIcon source) : m_source(std::move(source)) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        m_source.paint(painter, rect, Qt::AlignCenter, steadyMode(mode), state);
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return m_source.pixmap(size, steadyMode(mode), state);
    }
    QSize actualSize(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return m_source.actualSize(size, steadyMode(mode), state);
    }
    bool isNull() override { return m_source.isNull(); }
    QIconEngine *clone() const override { return new SteadyIconEngine(m_source); }

private:
    QIcon m_source;
};

/// Draws on a 16 x 16 grid scaled to the requested size, in the palette's Text color.
class DrawnIconEngine final : public QIconEngine {
public:
    using Draw = std::function<void(QPainter &, const std::function<QPointF(double, double)> &, double)>;
    DrawnIconEngine(Draw draw, Qt::PenCapStyle cap) : m_draw(std::move(draw)), m_cap(cap) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        const auto group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
        const QColor color = QGuiApplication::palette().color(group, QPalette::Text);
        const double side = std::min(rect.width(), rect.height());
        const double scale = side / 16.0;
        const QPointF origin(rect.x() + (rect.width() - side) / 2, rect.y() + (rect.height() - side) / 2);
        auto point = [&](double x, double y) { return QPointF(origin.x() + x * scale, origin.y() + y * scale); };

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        QPen pen(color, std::max(1.0, scale));
        pen.setCapStyle(m_cap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        m_draw(*painter, point, scale);
        painter->restore();
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter painter(&pm);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return pm;
    }
    QIconEngine *clone() const override { return new DrawnIconEngine(m_draw, m_cap); }

private:
    Draw m_draw;
    Qt::PenCapStyle m_cap;
};

} // namespace

QIcon steady(const QIcon &source)
{
    return QIcon(new SteadyIconEngine(source));
}

QIcon code()
{
    return QIcon(new DrawnIconEngine(
        [](QPainter &p, const auto &pt, double) {
            p.drawPolyline(QList<QPointF>{pt(5, 4.5), pt(1.5, 8), pt(5, 11.5)});   // <
            p.drawPolyline(QList<QPointF>{pt(11, 4.5), pt(14.5, 8), pt(11, 11.5)}); // >
            p.drawLine(pt(9.25, 3), pt(6.75, 13));                                  // /
        },
        Qt::RoundCap));
}

QIcon table()
{
    return QIcon(new DrawnIconEngine(
        [](QPainter &p, const auto &pt, double scale) {
            p.drawRoundedRect(QRectF(pt(1.5, 2.5), pt(14.5, 13.5)), 2 * scale, 2 * scale);
            p.drawLine(pt(1.5, 6), pt(14.5, 6)); // header row
            p.drawLine(pt(1.5, 9.75), pt(14.5, 9.75));
            p.drawLine(pt(6, 6), pt(6, 13.5)); // first column
        },
        Qt::FlatCap));
}

} // namespace xmluvation::icons
