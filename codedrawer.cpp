#include "codedrawer.h"
#include "codeview.h"

#include <QAbstractButton>
#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>

namespace {
constexpr int kHandleWidth = 26;
constexpr int kHandleHeight = 136;
constexpr int kHandleTop = 12;

// Vertical tab with a chevron and the label "Pseudocode"
class DrawerHandle : public QAbstractButton
{
public:
    explicit DrawerHandle(QWidget *parent) : QAbstractButton(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);   // repaint on hover for the highlight
        setToolTip("Show or hide the pseudocode");
    }
    bool pointsRight = true;   // chevron direction: right = collapse

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        QPainterPath tab;   // rounded on the left, flush with the panel on the right
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, 0, -0.5);
        tab.addRoundedRect(r.adjusted(0, 0, 8, 0), 7, 7);
        p.fillPath(tab, underMouse() ? QColor(52, 56, 72) : QColor(38, 41, 54));
        p.setPen(QColor(78, 130, 245));
        p.drawPath(tab);

        p.setPen(QColor(215, 220, 230));
        QFont f = font();
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRect(0, 4, width(), 16), Qt::AlignCenter, pointsRight ? "›" : "‹");

        p.translate(width() / 2.0, height() / 2.0 + 10);
        p.rotate(-90);
        f.setBold(false);
        p.setFont(f);
        p.drawText(QRect(-height() / 2, -width() / 2, height(), width()), Qt::AlignCenter, "Pseudocode");
    }
};
}

CodeDrawer::CodeDrawer(QWidget *hostWidget)
    : QWidget(hostWidget)
    , host(hostWidget)
    , view(new CodeView(this))
    , handle(new DrawerHandle(this))
    , slide(new QPropertyAnimation(this, "pos", this))
{
    slide->setDuration(220);
    slide->setEasingCurve(QEasingCurve::OutCubic);
    connect(handle, &QAbstractButton::clicked, this, [this] { setExpanded(!expanded); });

    host->installEventFilter(this);
    relayout();
    raise();
}

void CodeDrawer::setCode(const QString &title, const QStringList &lines)
{
    view->setCode(title, lines);
    relayout();
}

void CodeDrawer::setCurrentLine(int line)
{
    view->setCurrentLine(line);
}

void CodeDrawer::setExpanded(bool expand, bool animate)
{
    expanded = expand;
    static_cast<DrawerHandle *>(handle)->pointsRight = expand;
    handle->update();
    if (expand) view->show();

    slide->stop();
    notifyCovered();
    if (!animate) {
        move(targetPos());
        view->setVisible(expand);
        return;
    }
    slide->setStartValue(pos());
    slide->setEndValue(targetPos());
    disconnect(slide, &QPropertyAnimation::finished, nullptr, nullptr);
    if (!expand)
        connect(slide, &QPropertyAnimation::finished, view, &QWidget::hide);
    slide->start();
}

bool CodeDrawer::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == host && event->type() == QEvent::Resize)
        relayout();
    return QWidget::eventFilter(watched, event);
}

int CodeDrawer::panelWidth() const
{
    return view->sizeHint().width();
}

int CodeDrawer::coveredWidth() const
{
    return expanded ? kHandleWidth + panelWidth() : kHandleWidth;
}

void CodeDrawer::notifyCovered()
{
    if (coveredWidth() == lastCovered) return;
    lastCovered = coveredWidth();
    emit coveredWidthChanged(lastCovered);
}

QPoint CodeDrawer::targetPos() const
{
    return QPoint(host->width() - coveredWidth(), 0);
}

void CodeDrawer::relayout()
{
    const int h = host->height();
    resize(kHandleWidth + panelWidth(), h);
    handle->setGeometry(0, kHandleTop, kHandleWidth, kHandleHeight);
    view->setGeometry(kHandleWidth, 0, panelWidth(), h);
    if (slide->state() != QAbstractAnimation::Running)
        move(targetPos());
    raise();
    notifyCovered();
}
