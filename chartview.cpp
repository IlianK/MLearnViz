#include "chartview.h"

#include <QMouseEvent>
#include <QPainter>
#include <cmath>
#include <limits>

namespace {
const QColor kBackground(30, 32, 40);
const QColor kGrid(54, 58, 72);
const QColor kText(215, 220, 230);
const QColor kDim(140, 146, 162);

// 1, 2 or 5 times a power of ten
double niceStep(double range)
{
    const double power = std::pow(10.0, std::floor(std::log10(range)));
    for (double f : {1.0, 2.0, 5.0})
        if (range / (f * power) <= 3.5) return f * power;
    return 10.0 * power;
}
}

ChartView::ChartView(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(150);
    setMouseTracking(true);
}

void ChartView::setTitle(const QString &newTitle)
{
    title = newTitle;
    update();
}

void ChartView::setLines(const QVector<Line> &newLines)
{
    lines = newLines;
    update();
}

void ChartView::setPlaces(const QStringList &names)
{
    places = names;
    update();
}

void ChartView::setMarker(int place)
{
    marker = place;
    update();
}

void ChartView::setLogarithmic(bool on)
{
    logarithmic = on;
    update();
}

void ChartView::setCut(double times)
{
    cut = times;
    update();
}

void ChartView::setHint(const QString &text)
{
    hint = text;
    update();
}

QRectF ChartView::area() const
{
    return QRectF(rect()).adjusted(44, 30, -18, -27);
}

double ChartView::xOf(double x, double low, double high) const
{
    if (!places.isEmpty()) return places.size() < 2 ? 0.5 : x / (places.size() - 1);
    if (high <= low) return 0.0;
    if (logarithmic) return std::log1p(x - low) / std::log1p(high - low);
    return (x - low) / (high - low);
}

int ChartView::placeAt(const QPointF &pos) const
{
    const QRectF a = area();
    if (places.size() < 2 || !QRectF(rect()).adjusted(0, 24, 0, 0).contains(pos)) return -1;
    return qBound(0, qRound((pos.x() - a.left()) / a.width() * (places.size() - 1)), int(places.size()) - 1);
}

void ChartView::mousePressEvent(QMouseEvent *event)
{
    const int place = placeAt(event->pos());
    if (place >= 0 && event->button() == Qt::LeftButton) emit placeClicked(place);
}

void ChartView::mouseMoveEvent(QMouseEvent *event)
{
    const int place = placeAt(event->pos());
    setCursor(place >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (place >= 0 && (event->buttons() & Qt::LeftButton) && place != marker) emit placeClicked(place);
}

void ChartView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(kBackground);
    p.drawRoundedRect(QRectF(rect()), 6, 6);

    QFont bold = font();
    bold.setBold(true);
    p.setFont(bold);
    p.setPen(kText);
    p.drawText(QPointF(12, 20), title);

    QFont small = font();
    small.setPointSizeF(font().pointSizeF() * 0.85);
    p.setFont(small);
    const QFontMetrics fm(small);

    // Legend, from the right
    double right = width() - 14.0;
    for (int i = lines.size() - 1; i >= 0; --i) {
        right -= fm.horizontalAdvance(lines[i].name);
        p.setPen(kDim);
        p.drawText(QPointF(right, 19), lines[i].name);
        right -= 18.0;
        p.setPen(QPen(lines[i].color, 2.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(right, 15), QPointF(right + 11, 15));
        right -= 12.0;
    }

    // Ranges. Very high values are cut off, or the interesting part would be flat.
    double low = 0.0, high = -std::numeric_limits<double>::infinity(), typical = 0.0;
    double firstX = std::numeric_limits<double>::infinity(), lastX = -firstX;
    bool any = false;
    for (const Line &line : lines) {
        double least = std::numeric_limits<double>::infinity();
        for (const QPointF &q : line.points) {
            if (!std::isfinite(q.y())) continue;
            any = true;
            low = qMin(low, q.y());
            high = qMax(high, q.y());
            least = qMin(least, q.y());
            firstX = qMin(firstX, q.x());
            lastX = qMax(lastX, q.x());
        }
        if (std::isfinite(least)) typical = qMax(typical, least);
    }
    const QRectF a = area();
    if (!any) {
        p.setPen(kDim);
        p.drawText(a, Qt::AlignCenter, hint);
        return;
    }
    if (low >= 0.0 && typical > 1e-6) high = qMin(high, cut * typical);
    if (high - low < 1e-9) high = low + 1.0;
    high += (high - low) * 0.06;

    const double step = niceStep(high - low);
    for (double y = std::ceil(low / step) * step; y <= high; y += step) {
        const double sy = a.bottom() - (y - low) / (high - low) * a.height();
        p.setPen(QPen(kGrid, 1.0));
        p.drawLine(QPointF(a.left(), sy), QPointF(a.right(), sy));
        p.setPen(kDim);
        const QString label = QString::number(std::abs(y) < step / 1e6 ? 0.0 : y, 'g', 4);
        p.drawText(QPointF(a.left() - 8 - fm.horizontalAdvance(label), sy + fm.ascent() / 2.0 - 1), label);
    }

    if (marker >= 0 && marker < places.size()) {
        const double sx = a.left() + xOf(marker, 0, 0) * a.width();
        p.setPen(QPen(QColor(78, 110, 242, 170), 9.0, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(QPointF(sx, a.top()), QPointF(sx, a.bottom()));
    }

    // x labels: every place that fits, or both ends of the range
    p.setPen(kDim);
    if (!places.isEmpty()) {
        double free = -1.0;
        for (int i = 0; i < places.size(); ++i) {
            const double w = fm.horizontalAdvance(places[i]);
            const double sx = a.left() + xOf(i, 0, 0) * a.width() - w / 2.0;
            if (sx < free) continue;
            p.setPen(i == marker ? kText : kDim);
            p.drawText(QPointF(sx, height() - 7.0), places[i]);
            free = sx + w + 5.0;
        }
    } else {
        const QString first = QString::number(firstX), last = QString::number(lastX);
        p.drawText(QPointF(a.left(), height() - 7.0), first);
        if (lastX > firstX)
            p.drawText(QPointF(a.right() - fm.horizontalAdvance(last), height() - 7.0), last);
    }

    p.setClipRect(a.adjusted(-5, -3, 5, 5));
    for (const Line &line : lines) {
        p.setPen(QPen(line.color, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPolygonF part;
        auto flush = [&] {
            if (part.size() > 1) p.drawPolyline(part);
            if (part.size() == 1 || (!places.isEmpty() && !part.isEmpty())) {
                p.save();
                p.setBrush(line.color);
                p.setPen(Qt::NoPen);
                for (const QPointF &q : part) p.drawEllipse(q, 2.6, 2.6);
                p.restore();
            }
            part.clear();
        };
        for (const QPointF &q : line.points) {
            if (!std::isfinite(q.y())) {
                flush();   // a gap where the value doesn't exist
                continue;
            }
            const double sy = a.bottom() - (q.y() - low) / (high - low) * a.height();
            part << QPointF(a.left() + xOf(q.x(), firstX, lastX) * a.width(), qMax(sy, a.top() - 400.0));
        }
        flush();
    }
}
