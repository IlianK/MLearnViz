#include "plotview.h"
#include "learners/learnerregistry.h"

#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QTimer>
#include <algorithm>
#include <cmath>

using namespace Palette;

namespace {
constexpr int kFrameMs = 16;                            // ~60 FPS
constexpr qint64 kMaxStepTimePerFrameNs = 12'000'000;   // keep the UI responsive
constexpr int kMargin = 10;
constexpr double kGrabDistance = 11.0;
constexpr double kAddDistance = 22.0;                   // between points while dragging
constexpr int kMaxPoints = 1000;

QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t, a.greenF() * (1 - t) + b.greenF() * t,
                            a.blueF() * (1 - t) + b.blueF() * t);
}

// Connects pieces that share an end into long lines
QVector<QPolygonF> joined(const QVector<QLineF> &pieces)
{
    auto key = [](const QPointF &p) { return qint64(qRound(p.x() * 16)) << 32 | quint32(qRound(p.y() * 16)); };
    QHash<qint64, QVector<int>> at;
    for (int i = 0; i < pieces.size(); ++i) {
        at[key(pieces[i].p1())] << i;
        at[key(pieces[i].p2())] << i;
    }
    QVector<bool> used(pieces.size(), false);
    auto follow = [&](QPolygonF &line) {
        for (bool found = true; found;) {
            found = false;
            const qint64 end = key(line.last());
            for (int i : at.value(end)) {
                if (used[i]) continue;
                used[i] = found = true;
                line << (key(pieces[i].p1()) == end ? pieces[i].p2() : pieces[i].p1());
                break;
            }
        }
    };
    QVector<QPolygonF> lines;
    for (int i = 0; i < pieces.size(); ++i) {
        if (used[i]) continue;
        used[i] = true;
        QPolygonF line;
        line << pieces[i].p1() << pieces[i].p2();
        follow(line);
        std::reverse(line.begin(), line.end());
        follow(line);
        lines << line;
    }
    return lines;
}

QColor withAlpha(QColor c, int alpha)
{
    c.setAlpha(alpha);
    return c;
}
}

QColor Palette::cluster(int index)
{
    static const QColor colors[] = {{96, 178, 255}, {255, 165, 70}, {90, 205, 130}, {214, 130, 235},
                                    {250, 215, 90}, {240, 110, 120}, {80, 210, 215}, {190, 150, 110},
                                    {150, 160, 255}, {180, 220, 100}};
    return index < 0 ? kNoise : colors[index % 10];
}

PlotView::PlotView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(200, 130);
    setMouseTracking(true);

    timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer);
    timer->setInterval(kFrameMs);
    connect(timer, &QTimer::timeout, this, &PlotView::onTick);

    measureDelay = new QTimer(this);
    measureDelay->setSingleShot(true);
    measureDelay->setInterval(250);
    connect(measureDelay, &QTimer::timeout, this, [this] {
        timeMs = Fitting::measureMs(key, allSettings.value(key), data);
        timeReady = true;
        emit trainingTimeChanged(Fitting::formatMs(timeMs));
    });

    modelClock.start();
    sourceKey = Datasets::keys(Task::Regression).first();
    data = Datasets::generate(Task::Regression, sourceKey, count, noise, QRandomGenerator::global()->generate());
    key = LearnerRegistry::keys(Task::Regression).first();
    createLearner();
}

PlotView::~PlotView() = default;

// --- The points ------------------------------------------------------------

void PlotView::generate(const QString &datasetKey)
{
    sourceKey = datasetKey;
    data = Datasets::generate(data.task, sourceKey, count, noise, QRandomGenerator::global()->generate());
    hovered = grabbed = -1;
    restartLearning(false);
}

void PlotView::setCount(int newCount)
{
    count = newCount;
    stored.clear();
    generate(sourceKey);
}

void PlotView::setNoise(double newNoise)
{
    noise = newNoise;
    stored.clear();
    generate(sourceKey);
}

void PlotView::clearPoints()
{
    data.samples.clear();
    hovered = grabbed = -1;
    restartLearning(false);
}

void PlotView::pointsEdited()
{
    restartLearning(true);
}

// --- The algorithm ---------------------------------------------------------

void PlotView::createLearner()
{
    algo = LearnerRegistry::create(key);
    Fitting::apply(*algo, allSettings.value(key));
    restartLearning(false);
    emit learnerChanged();
}

void PlotView::chooseLearner(const QString &newKey)
{
    const Task next = LearnerRegistry::task(newKey);
    if (next != data.task) {
        stored[int(data.task)] = {data, sourceKey};
        if (stored.contains(int(next))) {
            const Stored s = stored.take(int(next));
            data = s.data;
            sourceKey = s.sourceKey;
        } else {
            sourceKey = Datasets::keys(next).first();
            data = Datasets::generate(next, sourceKey, count, noise, QRandomGenerator::global()->generate());
        }
        hovered = grabbed = -1;
    }
    key = newKey;
    setRunning(false);
    createLearner();
}

void PlotView::changeSetting(const QString &param, int index)
{
    allSettings[key][param] = index;
    algo->setParam(param, index);
    restartLearning(true);
    emit learnerChanged();
    emit codeLineChanged(algo->currentLine());
}

// A finished model is learned again right away, so it follows every change
void PlotView::restartLearning(bool keepFinished)
{
    const bool wasFinished = algo->isFinished() && !past.isEmpty();
    setRunning(false);
    algo->attach(data);
    past.clear();
    record();
    emit codeLineChanged(-1);
    emit dataChanged();
    if (keepFinished && wasFinished && !algo->isFinished())
        refit();
    else
        emit progressed();
    scheduleMeasure();
    modelDirty = true;
    update();
}

void PlotView::refit()
{
    while (!algo->step()) record();
    record();
    modelDirty = true;
    emit codeLineChanged(algo->currentLine());
    emit progressed();
    emit finished(summary());
    update();
}

// Remembers the scores after each round; later rounds are thinned out
void PlotView::record()
{
    const int round = algo->round();
    const bool isNew = past.isEmpty() || round > past.last().round;
    const bool worthIt = past.isEmpty() || round < 100 || round >= past.last().round * 1.01;
    if (!(isNew && worthIt) && !algo->isFinished()) return;
    current = Metrics::evaluate(*algo, data);
    if (isNew)
        past << HistoryPoint{round, current};
    else
        past.last().scores = current;
}

void PlotView::play()
{
    if (data.samples.isEmpty()) {
        emit message("There are no points yet: click on the plane to add some, or press Generate");
        return;
    }
    if (algo->isFinished()) restart();
    if (algo->isFinished()) {
        emit message("All points are held back for testing: add a few more");
        return;
    }
    setRunning(true);
}

void PlotView::pause()
{
    setRunning(false);
}

void PlotView::stepOnce()
{
    setRunning(false);
    if (algo->isFinished()) return;
    const bool done = algo->step();
    record();
    afterSteps(done);
}

void PlotView::restart()
{
    setRunning(false);
    algo->reset();
    past.clear();
    record();
    emit codeLineChanged(-1);
    emit progressed();
    modelDirty = true;
    update();
}

void PlotView::setStepsPerSecond(double sps)
{
    stepsPerSecond = qMax(1.0, sps);
}

void PlotView::setRightInset(int px)
{
    rightInset = qMax(0, px);
    modelDirty = true;
    update();
}

void PlotView::setLaneMode()
{
    laneMode = true;
    setMouseTracking(false);
}

void PlotView::setShared(const Dataset &dataset, const QHash<QString, Settings> &settings)
{
    setRunning(false);
    data = dataset;
    allSettings = settings;
    if (LearnerRegistry::task(key) != data.task)
        key = LearnerRegistry::keys(data.task).first();
    createLearner();
}

bool PlotView::advance(int steps)
{
    if (!running) return true;
    bool done = false;
    for (int s = 0; s < steps && !done; ++s) {
        done = algo->step();
        record();
    }
    afterSteps(done);
    return done;
}

void PlotView::setRunning(bool on)
{
    if (on == running) return;
    running = on;
    if (on && !laneMode) {   // lanes are stepped by the race clock
        stepBudget = 0.0;
        frameClock.start();
        timer->start();
    } else {
        timer->stop();
    }
    update();   // the picture may have lagged behind
    emit runningChanged(on);
}

void PlotView::onTick()
{
    const double dtMs = qMin<double>(frameClock.restart(), 100.0);
    stepBudget += stepsPerSecond * dtMs / 1000.0;
    if (stepBudget < 1.0) return;

    QElapsedTimer work;
    work.start();
    bool done = false;
    for (qint64 s = 1; stepBudget >= 1.0 && !done; ++s) {
        stepBudget -= 1.0;
        done = algo->step();
        record();
        if ((s & 15) == 0 && work.nsecsElapsed() > kMaxStepTimePerFrameNs) {
            stepBudget = 0.0;   // can't keep up: drop the backlog
            break;
        }
    }
    afterSteps(done);
}

void PlotView::afterSteps(bool done)
{
    modelDirty = true;
    emit codeLineChanged(algo->currentLine());
    emit progressed();
    update();
    if (!done) return;
    setRunning(false);
    emit finished(summary());
}

QString PlotView::summary() const
{
    const QString name = LearnerRegistry::displayName(key);
    if (algo->hasDiverged())
        return QString("%1 went out of control after %2 epochs: the learning rate is too big")
            .arg(name).arg(algo->round());
    if (data.task == Task::Clustering) {
        QString text = QString("%1 found %2").arg(name, algo->modelText());
        if (!std::isnan(current.silhouette))
            text += QString(" (silhouette %1)").arg(Metrics::formatPlain(current.silhouette));
        return text;
    }
    const QString rounds = QString("%1 %2%3").arg(QLocale().toString(algo->round()),
                                                  algo->roundName().toLower(), algo->round() == 1 ? "" : "s");
    return QString("%1 finished after %2: training error %3, test error %4")
        .arg(name, rounds, Metrics::formatError(data.task, current.trainError),
             Metrics::formatError(data.task, current.testError));
}

void PlotView::scheduleMeasure()
{
    timeReady = false;
    emit trainingTimeChanged(QString::fromUtf8("…"));
    measureDelay->start();
}

// --- Geometry --------------------------------------------------------------

double PlotView::scale() const
{
    return qMax(1.0, qMin((width() - rightInset - 2.0 * kMargin) / Dataset::kWidth,
                          (height() - 2.0 * kMargin) / Dataset::kHeight));
}

QRectF PlotView::plane() const
{
    const double s = scale();
    const QSizeF size(Dataset::kWidth * s, Dataset::kHeight * s);
    return QRectF(QPointF((width() - rightInset - size.width()) / 2.0, (height() - size.height()) / 2.0), size);
}

QPointF PlotView::toScreen(double x, double y) const
{
    const QRectF r = plane();
    return QPointF(r.left() + x * scale(), r.bottom() - y * scale());   // y points up
}

QPointF PlotView::toPlane(const QPointF &pos) const
{
    const QRectF r = plane();
    return QPointF((pos.x() - r.left()) / scale(), (r.bottom() - pos.y()) / scale());
}

int PlotView::pointAt(const QPointF &pos) const
{
    int best = -1;
    double nearest = kGrabDistance * kGrabDistance;
    for (int i = 0; i < data.samples.size(); ++i) {
        const QPointF d = toScreen(data.samples[i].x, data.samples[i].y) - pos;
        const double distance = d.x() * d.x() + d.y() * d.y();
        if (distance < nearest) {
            nearest = distance;
            best = i;
        }
    }
    return best;
}

// --- Editing ---------------------------------------------------------------

bool PlotView::addPoint(const QPointF &pos)
{
    if (!plane().contains(pos)) return false;
    if (data.samples.size() >= kMaxPoints) {
        emit message(QString("%1 points are the maximum").arg(kMaxPoints));
        return false;
    }
    Sample s;
    const QPointF at = toPlane(pos);
    s.x = at.x();
    s.y = at.y();
    s.label = data.task == Task::Classification && brush == Brush::Orange ? 1 : 0;
    s.test = data.task != Task::Clustering && QRandomGenerator::global()->generateDouble() < Dataset::kTestShare;
    data.samples << s;
    lastAdded = pos;
    return true;
}

void PlotView::erase(const QPointF &pos)
{
    const int i = pointAt(pos);
    if (i < 0) return;
    data.samples.remove(i);
    hovered = -1;
    pointsEdited();
}

void PlotView::mousePressEvent(QMouseEvent *event)
{
    const QPointF pos = event->pos();
    if (laneMode) {
        emit message("Race lanes are read-only: leave the race to change the points");
        return;
    }
    if (event->button() == Qt::RightButton || (event->button() == Qt::LeftButton && brush == Brush::Eraser)) {
        drag = Drag::Erase;
        erase(pos);
        return;
    }
    if (event->button() != Qt::LeftButton) return;
    grabbed = pointAt(pos);
    if (grabbed >= 0) {
        drag = Drag::Move;
        setCursor(Qt::ClosedHandCursor);
    } else if (addPoint(pos)) {
        drag = Drag::Add;
        pointsEdited();
    }
}

void PlotView::mouseMoveEvent(QMouseEvent *event)
{
    if (laneMode) return;
    const QPointF pos = event->pos();
    switch (drag) {
    case Drag::None: {
        const int over = pointAt(pos);
        if (over != hovered) {
            hovered = over;
            update();
        }
        setCursor(over < 0 ? Qt::CrossCursor : brush == Brush::Eraser ? Qt::PointingHandCursor : Qt::OpenHandCursor);
        break;
    }
    case Drag::Add: {
        const QPointF d = pos - lastAdded;
        if (std::hypot(d.x(), d.y()) >= kAddDistance && addPoint(pos)) pointsEdited();
        break;
    }
    case Drag::Move: {
        const QPointF at = toPlane(pos);
        data.samples[grabbed].x = qBound(0.0, at.x(), Dataset::kWidth);
        data.samples[grabbed].y = qBound(0.0, at.y(), Dataset::kHeight);
        pointsEdited();
        break;
    }
    case Drag::Erase:
        erase(pos);
        break;
    }
}

void PlotView::mouseReleaseEvent(QMouseEvent *)
{
    drag = Drag::None;
    grabbed = -1;
}

void PlotView::resizeEvent(QResizeEvent *)
{
    modelDirty = true;
}

void PlotView::leaveEvent(QEvent *)
{
    if (hovered < 0) return;
    hovered = -1;
    update();
}

// --- Painting --------------------------------------------------------------

void PlotView::updateModel()
{
    // While running, the picture may lag a little behind instead of slowing everything down
    if (!modelDirty || (running && modelClock.elapsed() < 40)) return;
    modelDirty = false;
    modelClock.start();
    surface = QImage();
    contour.clear();
    curve.clear();
    memberCurves.clear();
    if (past.isEmpty() || data.samples.isEmpty()) return;

    const QRectF r = plane();
    if (data.task == Task::Regression) {
        auto trace = [&](int member) {
            QPolygonF line;
            for (double x = 0.0; x <= r.width(); x += 2.0) {
                const double at = x / scale();
                const double y = member < 0 ? algo->predict(at, 0.0) : algo->predictMember(member, at, 0.0);
                line << QPointF(x, r.height() - qBound(-5.0, y, Dataset::kHeight + 5.0) * scale());
            }
            return line;
        };
        curve = trace(-1);
        for (int i = 0; i < algo->memberCount(); ++i) memberCurves << trace(i);
        return;
    }

    const double cell = 4.0;
    const int columns = int(r.width() / cell) + 2, rows = int(r.height() / cell) + 2;
    surface = QImage(columns, rows, QImage::Format_RGB32);
    QVector<double> values(columns * rows);
    for (int row = 0; row < rows; ++row) {
        auto *pixels = reinterpret_cast<QRgb *>(surface.scanLine(row));
        for (int column = 0; column < columns; ++column) {
            const double x = column * cell / scale();
            const double y = Dataset::kHeight - row * cell / scale();
            if (data.task == Task::Clustering) {
                const int c = algo->clusterAt(x, y);
                pixels[column] = (c < 0 ? kPlane : mix(kPlane, cluster(c), 0.22)).rgb();
            } else {
                const double p = algo->predict(x, y);
                values[row * columns + column] = p;
                const double sure = qMin(1.0, std::abs(p - 0.5) * 2.0);
                pixels[column] = mix(kPlane, p > 0.5 ? kOrange : kBlue, 0.06 + 0.36 * sure).rgb();
            }
        }
    }
    if (data.task == Task::Classification) traceContour(values, columns, rows, cell);
}

// Marching squares: the line where both classes are equally likely
void PlotView::traceContour(const QVector<double> &values, int columns, int rows, double cell)
{
    QVector<QLineF> pieces;
    for (int row = 0; row + 1 < rows; ++row)
        for (int column = 0; column + 1 < columns; ++column) {
            const double corners[4] = {values[row * columns + column] - 0.5,
                                       values[row * columns + column + 1] - 0.5,
                                       values[(row + 1) * columns + column + 1] - 0.5,
                                       values[(row + 1) * columns + column] - 0.5};
            static const double at[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            QVector<QPointF> cuts;
            for (int e = 0; e < 4; ++e) {
                const double a = corners[e], b = corners[(e + 1) % 4];
                if ((a > 0) == (b > 0)) continue;
                const double t = a / (a - b);
                cuts << QPointF((column + at[e][0] + t * (at[(e + 1) % 4][0] - at[e][0])) * cell,
                                (row + at[e][1] + t * (at[(e + 1) % 4][1] - at[e][1])) * cell);
            }
            for (int i = 0; i + 1 < cuts.size(); i += 2) pieces << QLineF(cuts[i], cuts[i + 1]);
        }
    contour = joined(pieces);
}

void PlotView::paintEvent(QPaintEvent *)
{
    updateModel();
    QPainter p(this);
    p.fillRect(rect(), kBackground);
    p.setRenderHint(QPainter::Antialiasing);

    const QRectF r = plane();
    p.save();
    p.setClipRect(r);
    p.fillRect(r, kPlane);
    if (!surface.isNull()) {
        p.setRenderHint(QPainter::SmoothPixmapTransform, algo->roundName() == "Epoch");
        p.drawImage(QRectF(r.topLeft(), QSizeF(surface.size()) * 4.0).translated(-2.0, -2.0), surface);
    }
    p.setPen(QPen(withAlpha(kGrid, surface.isNull() ? 255 : 90), 1.0));
    for (int x = 1; x < int(Dataset::kWidth); ++x) p.drawLine(toScreen(x, 0), toScreen(x, Dataset::kHeight));
    for (int y = 1; y < int(Dataset::kHeight); ++y) p.drawLine(toScreen(0, y), toScreen(Dataset::kWidth, y));

    paintModel(p);
    if (!algo->isFinished()) paintScene(p);
    p.restore();
    paintPoints(p);

    if (data.samples.isEmpty()) {
        p.setPen(kNoise);
        p.drawText(r, Qt::AlignCenter, "Click to add points");
    }
}

void PlotView::paintModel(QPainter &p)
{
    const QRectF r = plane();
    if (data.task == Task::Regression) {
        p.save();
        p.translate(r.topLeft());
        p.setPen(QPen(withAlpha(kModel, 55), 1.0));
        for (const QPolygonF &line : memberCurves) p.drawPolyline(line);
        p.restore();

        // How far the model is off at each training point
        if (data.samples.size() <= 120 && !curve.isEmpty()) {
            p.setPen(QPen(withAlpha(kModel, 80), 1.0));
            for (const Sample &s : data.samples)
                if (!s.test)
                    p.drawLine(toScreen(s.x, s.y),
                               toScreen(s.x, qBound(-5.0, algo->predict(s.x, s.y), Dataset::kHeight + 5.0)));
        }
        p.save();
        p.translate(r.topLeft());
        p.setPen(QPen(kModel, laneMode ? 2.0 : 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(curve);
        p.restore();
        return;
    }
    if (data.task == Task::Classification) {
        p.setPen(QPen(QColor(255, 255, 255, algo->memberCount() > 0 || algo->roundName() == "Tree" ? 30 : 60), 1.0));
        for (const Learner::Segment &s : algo->borders())
            p.drawLine(toScreen(s.from.x(), s.from.y()), toScreen(s.to.x(), s.to.y()));
        p.save();
        p.translate(r.topLeft());
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(240, 242, 248), laneMode ? 1.6 : 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (const QPolygonF &line : contour) p.drawPolyline(line);
        p.restore();
    }
}

// What the latest step looked at
void PlotView::paintScene(QPainter &p)
{
    const Learner::Scene &scene = algo->scene();
    if (scene.box.isValid() && scene.splitAxis >= 0) {
        const QRectF box = QRectF(toScreen(scene.box.left(), scene.box.bottom()),
                                  toScreen(scene.box.right(), scene.box.top()));
        p.setPen(QPen(withAlpha(kBest, 200), 1.5, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(box.adjusted(1, 1, -1, -1));
        p.setPen(QPen(kCurrent, 2.0));
        if (scene.splitAxis == 0)
            p.drawLine(toScreen(scene.splitAt, scene.box.top()), toScreen(scene.splitAt, scene.box.bottom()));
        else
            p.drawLine(toScreen(scene.box.left(), scene.splitAt), toScreen(scene.box.right(), scene.splitAt));
    }
    if (scene.row < 0 || scene.row >= data.samples.size()) return;
    const Sample &s = data.samples[scene.row];
    const QPointF at = toScreen(s.x, s.y);
    p.setPen(QPen(kCurrent, 1.5));
    if (scene.radius > 0.0) {
        p.setBrush(withAlpha(kCurrent, 35));
        p.drawEllipse(at, scene.radius * scale(), scene.radius * scale());
    } else if (const int c = algo->clusterAt(s.x, s.y); c >= 0 && c < scene.centres.size()) {
        p.drawLine(at, toScreen(scene.centres[c].x(), scene.centres[c].y()));
    }
}

void PlotView::paintPoints(QPainter &p)
{
    const bool many = data.samples.size() > 160;
    const double size = laneMode ? (many ? 2.6 : 3.4) : (many ? 4.0 : 5.0);
    const bool showScene = !algo->isFinished() && algo->round() + algo->currentLine() > -1;
    const Learner::Scene &scene = algo->scene();
    QVector<bool> involved(data.samples.size(), false);
    if (showScene && data.task == Task::Clustering)
        for (int row : scene.rows)
            if (row < involved.size()) involved[row] = true;

    const QVector<int> clusters = algo->clusters();
    for (int i = 0; i < data.samples.size(); ++i) {
        const Sample &s = data.samples[i];
        QColor c = s.label == 1 ? kOrange : kBlue;
        bool noise = false;
        if (data.task == Task::Clustering) {
            const int own = i < clusters.size() ? clusters[i] : Learner::kNoCluster;
            noise = own == Learner::kNoise;
            c = own >= 0 ? cluster(own) : noise ? kNoise : QColor(205, 210, 222);
        }
        const QPointF at = toScreen(s.x, s.y);
        const double radius = i == hovered || i == grabbed ? size + 2.0 : size;
        if (noise) {
            const double arm = radius * 0.8;
            p.setPen(QPen(c, 1.6));
            p.drawLine(at + QPointF(-arm, -arm), at + QPointF(arm, arm));
            p.drawLine(at + QPointF(-arm, arm), at + QPointF(arm, -arm));
        } else if (s.test) {   // test points are rings
            p.setPen(QPen(c, 1.8));
            p.setBrush(kBackground);
            p.drawEllipse(at, radius - 0.6, radius - 0.6);
        } else {
            p.setPen(QPen(kBackground, 1.0));
            p.setBrush(c);
            p.drawEllipse(at, radius, radius);
        }
        if (involved[i] || (showScene && i == scene.row)) {
            p.setPen(QPen(i == scene.row ? kCurrent : QColor(240, 242, 248), 1.6));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(at, radius + 2.5, radius + 2.5);
        }
    }

    for (int c = 0; c < scene.centres.size(); ++c) {
        const QPointF at = toScreen(scene.centres[c].x(), scene.centres[c].y());
        const double arm = laneMode ? 6.0 : 8.0;
        QPainterPath cross;
        cross.moveTo(at + QPointF(-arm, 0));
        cross.lineTo(at + QPointF(arm, 0));
        cross.moveTo(at + QPointF(0, -arm));
        cross.lineTo(at + QPointF(0, arm));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(kBackground, 7.0, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(cross);
        p.setPen(QPen(cluster(c), 3.5, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(cross);
    }
}
