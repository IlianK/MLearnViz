#include "raceview.h"
#include "learners/learnerregistry.h"
#include "parampanel.h"
#include "plotview.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
const char *kBadgeStyle = "padding: 1px 8px; border-radius: 8px; font-weight: bold; color: white; background: %1;";
const char *kWinColor = "#2f9e5b";
const char *kLoseColor = "#5a6070";
const char *kDoneColor = "#4e6ef2";
constexpr int kColumns = 2;
constexpr int kMostLanes = 4;
constexpr double kInf = std::numeric_limits<double>::infinity();

// Label that shrinks with "…" instead of pushing its neighbours
class ElidedLabel : public QLabel
{
public:
    using QLabel::QLabel;
    QSize minimumSizeHint() const override { return QSize(0, QLabel::minimumSizeHint().height()); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(palette().color(QPalette::WindowText));
        p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter,
                   fontMetrics().elidedText(text(), Qt::ElideRight, width()));
    }
};

// "A, B and C"
QString joinNames(const QStringList &names)
{
    if (names.size() < 2) return names.join(QString());
    return QStringList(names.mid(0, names.size() - 1)).join(", ") + " and " + names.last();
}
}

RaceView::RaceView(Mode raceMode, QWidget *parent)
    : QWidget(parent)
    , mode(raceMode)
{
    clock = new QTimer(this);
    clock->setTimerType(Qt::PreciseTimer);
    clock->setInterval(16);
    connect(clock, &QTimer::timeout, this, &RaceView::onClockTick);

    lanes.resize(mode == Mode::Duel ? 2 : kMostLanes);
    layout = new QGridLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setHorizontalSpacing(12);
    layout->setVerticalSpacing(8);
    for (int i = 0; i < lanes.size(); ++i) createLane(i);
    for (int c = 0; c < kColumns; ++c) layout->setColumnStretch(c, 1);
}

QVector<RaceView::Metric> RaceView::metrics(Task task)
{
    if (task == Task::Clustering) return {Metric::Silhouette, Metric::TrainingTime};
    return {Metric::TestError, Metric::TrainError, Metric::TrainingTime};
}

QString RaceView::metricName(Metric m)
{
    switch (m) {
    case Metric::TestError:    return "Test error";
    case Metric::TrainError:   return "Training error";
    case Metric::Silhouette:   return "Silhouette";
    case Metric::TrainingTime: return "Training time";
    }
    return QString();
}

int RaceView::laneCount() const
{
    return mode == Mode::Duel ? 2 : int(qMin(LearnerRegistry::keys(task).size(), lanes.size()));
}

void RaceView::createLane(int index)
{
    Lane &lane = lanes[index];
    lane.box = new QWidget(this);
    lane.box->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // equal columns
    auto *v = new QVBoxLayout(lane.box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(3);

    auto *header = new QHBoxLayout;
    header->setSpacing(10);
    if (mode == Mode::Duel) {
        lane.combo = new QComboBox(lane.box);
        lane.params = new ParamPanel(lane.box);
        header->addWidget(lane.combo);
        header->addWidget(lane.params, 1);
        connect(lane.combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, index] {
            Lane &l = lanes[index];
            l.view->chooseLearner(l.combo->currentData().toString());
            l.params->showLearner(l.view->learner(), 1);
            restart();   // a fair race needs both lanes to start together
        });
        connect(lane.params, &ParamPanel::changed, this, [this, index](const QString &key, int value) {
            lanes[index].view->changeSetting(key, value);
            restart();
        });
    } else {
        lane.name = new ElidedLabel(lane.box);
        lane.name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        QFont f = lane.name->font();
        f.setBold(true);
        lane.name->setFont(f);
        header->addWidget(lane.name, 1);
    }
    lane.badge = new QLabel(lane.box);
    lane.badge->hide();
    header->addWidget(lane.badge);
    v->addLayout(header);

    auto *info = new QHBoxLayout;
    lane.stats = new ElidedLabel(lane.box);
    lane.stats->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    lane.time = new QLabel(lane.box);
    lane.time->setToolTip("Real time learning takes, without animation");
    for (QLabel *l : {lane.stats, lane.time}) l->setStyleSheet("color: #a0a6b4;");
    info->addWidget(lane.stats, 1);
    info->addWidget(lane.time);
    v->addLayout(info);

    lane.view = new PlotView(lane.box);
    lane.view->setLaneMode();
    v->addWidget(lane.view, 1);
    layout->addWidget(lane.box, index / kColumns, index % kColumns);

    connect(lane.view, &PlotView::progressed, this, [this, index] { updateStatsText(index); });
    connect(lane.view, &PlotView::trainingTimeChanged, this, [this, index](const QString &text) {
        lanes[index].time->setText(text);
        if (metric == Metric::TrainingTime && isFinished())
            announceResult();   // the result was waiting for this timing
    });
    connect(lane.view, &PlotView::finished, this, [this, index] { onLaneFinished(index); });
    connect(lane.view, &PlotView::runningChanged, this, [this] { emit runningChanged(isRunning()); });
    connect(lane.view, &PlotView::message, this, &RaceView::message);
}

void RaceView::updateStatsText(int index)
{
    const Lane &l = lanes[index];
    const Scores &s = l.view->scores();
    const Learner &algo = l.view->learner();
    const QString dot = QString::fromUtf8(" · ");
    if (task == Task::Clustering)
        l.stats->setText(algo.modelText() + dot + "silhouette " + Metrics::formatPlain(s.silhouette));
    else
        l.stats->setText("training " + Metrics::formatError(task, s.trainError) + dot + "test "
                         + Metrics::formatError(task, s.testError) + dot + algo.modelText());
    if (l.name) {
        const Learner::Param main = algo.params().first();
        l.name->setText(QString("%1  (%2 %3)").arg(LearnerRegistry::displayName(l.view->learnerKey()),
                                                   main.label.toLower(), main.text(algo.paramIndex(main.key))));
    }
}

void RaceView::setShared(const Dataset &data, const QHash<QString, Settings> &settings)
{
    clock->stop();
    const QStringList keys = LearnerRegistry::keys(data.task);
    const bool newTask = data.task != task || (mode == Mode::Duel && lanes[0].combo->count() == 0);
    task = data.task;

    for (int i = 0; i < lanes.size(); ++i) {
        Lane &l = lanes[i];
        l.box->setVisible(i < laneCount());
        if (i >= laneCount()) continue;
        if (mode == Mode::Duel && newTask) {
            const QSignalBlocker block(l.combo);
            l.combo->clear();
            for (const QString &k : keys) l.combo->addItem(LearnerRegistry::displayName(k), k);
            l.combo->setCurrentIndex(i);
        }
        l.view->setShared(data, settings);
        l.view->chooseLearner(mode == Mode::Duel ? l.combo->currentData().toString() : keys[i]);
        if (l.params) l.params->showLearner(l.view->learner(), 1);
    }
    for (int r = 0; r < layout->rowCount(); ++r)
        layout->setRowStretch(r, r * kColumns < laneCount() ? 1 : 0);
    clearResults();
}

void RaceView::setMetric(Metric m)
{
    metric = m;
    if (isFinished()) announceResult();   // re-rank the finished race
}

void RaceView::play()
{
    if (isFinished()) restart();   // replay the same race
    for (int i = 0; i < laneCount(); ++i)
        if (!lanes[i].finished) lanes[i].view->play();
    carry = 0.0;
    frameClock.start();
    clock->start();
}

void RaceView::pause()
{
    clock->stop();
    for (Lane &l : lanes) l.view->pause();
}

void RaceView::onClockTick()
{
    const double dtMs = qMin<double>(frameClock.restart(), 100.0);
    carry += stepsPerSecond * dtMs / 1000.0 * loadScale;
    const int steps = int(carry);
    carry -= steps;

    QElapsedTimer work;
    work.start();
    bool anyRunning = false;
    for (int i = 0; i < laneCount(); ++i) {
        if (!lanes[i].view->isRunning()) continue;
        if (steps > 0) lanes[i].view->advance(steps);
        anyRunning = true;
    }
    if (!anyRunning) {
        clock->stop();
        return;
    }

    // Keep the UI responsive by slowing every lane by the same factor
    const qint64 ms = work.elapsed();
    if (ms > 12)
        loadScale = qMax(0.01, loadScale * 0.8);
    else if (ms < 8 && loadScale < 1.0)
        loadScale = qMin(1.0, loadScale * 1.1);
}

// One step for every lane, so stepping stays fair
void RaceView::stepOnce()
{
    clock->stop();
    for (int i = 0; i < laneCount(); ++i)
        if (!lanes[i].finished) lanes[i].view->stepOnce();
}

void RaceView::restart()
{
    clock->stop();
    loadScale = 1.0;
    for (int i = 0; i < laneCount(); ++i) lanes[i].view->restart();
    clearResults();
}

void RaceView::setStepsPerSecond(double sps)
{
    stepsPerSecond = qMax(1.0, sps);
    loadScale = 1.0;
}

bool RaceView::isRunning() const
{
    return std::any_of(lanes.cbegin(), lanes.cend(), [](const Lane &l) { return l.view->isRunning(); });
}

bool RaceView::isFinished() const
{
    return std::all_of(lanes.cbegin(), lanes.cbegin() + laneCount(), [](const Lane &l) { return l.finished; });
}

QString RaceView::title() const
{
    if (mode == Mode::Grid) return QString("%1 algorithms").arg(laneCount());
    return laneName(lanes[0]) + " vs " + laneName(lanes[1]);
}

QString RaceView::laneName(const Lane &lane) const
{
    const QString name = LearnerRegistry::displayName(lane.view->learnerKey());
    if (mode == Mode::Grid || lanes[0].view->learnerKey() != lanes[1].view->learnerKey()) return name;
    const Learner::Param main = lane.view->learner().params().first();   // same algorithm twice
    return QString("%1 (%2 %3)").arg(name, main.label.toLower(),
                                     main.text(lane.view->learner().paramIndex(main.key)));
}

double RaceView::metricValue(const Lane &l) const
{
    const Scores &s = l.view->scores();
    double value = 0.0;
    switch (metric) {
    case Metric::TestError:    value = s.testError; break;
    case Metric::TrainError:   value = s.trainError; break;
    case Metric::Silhouette:   value = -s.silhouette; break;
    case Metric::TrainingTime: value = l.view->trainingMs(); break;
    }
    return std::isfinite(value) ? value : kInf;
}

QString RaceView::metricText(const Lane &l) const
{
    const Scores &s = l.view->scores();
    switch (metric) {
    case Metric::TestError:    return Metrics::formatError(task, s.testError);
    case Metric::TrainError:   return Metrics::formatError(task, s.trainError);
    case Metric::Silhouette:   return Metrics::formatPlain(s.silhouette);
    case Metric::TrainingTime: return Fitting::formatMs(l.view->trainingMs());
    }
    return QString();
}

void RaceView::clearResults()
{
    for (int i = 0; i < laneCount(); ++i) {
        lanes[i].finished = false;
        lanes[i].badge->hide();
        updateStatsText(i);
    }
}

void RaceView::setBadge(Lane &lane, const QString &text, const char *color)
{
    lane.badge->setStyleSheet(QString(kBadgeStyle).arg(color));
    lane.badge->setText(text);
    lane.badge->show();
}

void RaceView::onLaneFinished(int index)
{
    lanes[index].finished = true;
    updateStatsText(index);
    setBadge(lanes[index], "Finished", kDoneColor);
    if (isFinished()) announceResult();
}

// Equal values share a rank
void RaceView::announceResult()
{
    QVector<Lane *> ranked;
    for (int i = 0; i < laneCount(); ++i) {
        if (metric == Metric::TrainingTime && !lanes[i].view->hasTrainingTime())
            return;   // called again once the timing arrives
        ranked << &lanes[i];
    }
    std::stable_sort(ranked.begin(), ranked.end(),
                     [this](const Lane *a, const Lane *b) { return metricValue(*a) < metricValue(*b); });

    const double best = metricValue(*ranked.first());
    if (std::isinf(best)) {
        for (Lane *l : ranked) setBadge(*l, "No result", kLoseColor);
        emit raceFinished("No algorithm has a result for " + metricName(metric).toLower());
        return;
    }
    QStringList winners, results;
    for (Lane *l : ranked) {
        const double value = metricValue(*l);
        const int rank = 1 + int(std::count_if(ranked.cbegin(), ranked.cend(),
                                               [&](const Lane *o) { return metricValue(*o) < value; }));
        if (rank == 1) winners << laneName(*l);
        else results << laneName(*l) + " " + metricText(*l);
        if (std::isinf(value))
            setBadge(*l, "No result", kLoseColor);
        else
            setBadge(*l, QString("#%1").arg(rank), rank == 1 ? kWinColor : kLoseColor);
    }
    const QString what = metricName(metric).toLower();
    QString text = winners.size() == 1
        ? winners.first() + (metric == Metric::Silhouette ? " wins with the highest " : " wins with the lowest ") + what
        : "Tie between " + joinNames(winners) + " on " + what;
    text += ": " + metricText(*ranked.first());
    if (!results.isEmpty()) text += " (" + results.join(", ") + ")";
    emit raceFinished(text);
}
