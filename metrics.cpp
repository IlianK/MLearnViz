#include "metrics.h"
#include "learners/learnerregistry.h"

#include <QElapsedTimer>
#include <algorithm>
#include <cmath>

namespace {
constexpr int kMaxRuns = 7;
constexpr qint64 kRepeatBudgetNs = 20'000'000;

double errorOn(const Learner &learner, const Dataset &data, bool test)
{
    double sum = 0.0;
    int count = 0;
    for (const Sample &s : data.samples) {
        if (s.test != test) continue;
        ++count;
        const double guess = learner.predict(s.x, s.y);
        if (data.task == Task::Regression)
            sum += (guess - s.y) * (guess - s.y);
        else if ((guess > 0.5 ? 1 : 0) != s.label)
            sum += 100.0;
    }
    return count == 0 ? Scores::kNone : sum / count;
}
}

Scores Metrics::evaluate(const Learner &learner, const Dataset &data, bool withSilhouette)
{
    Scores scores;
    if (data.task != Task::Clustering) {
        scores.trainError = errorOn(learner, data, false);
        scores.testError = errorOn(learner, data, true);
        return scores;
    }
    const QVector<int> clusters = learner.clusters();
    if (withSilhouette)
        scores.silhouette = silhouette(data.samples, clusters);
    const QVector<QPointF> &centres = learner.scene().centres;
    double sum = 0.0;
    int count = 0;
    for (int i = 0; i < clusters.size() && !centres.isEmpty(); ++i) {
        if (clusters[i] < 0) continue;
        const QPointF d = centres[clusters[i]] - QPointF(data.samples[i].x, data.samples[i].y);
        sum += d.x() * d.x() + d.y() * d.y();
        ++count;
    }
    if (count > 0) scores.spread = sum / count;
    return scores;
}

double Metrics::silhouette(const QVector<Sample> &points, const QVector<int> &clusters)
{
    int k = 0;
    for (int c : clusters) k = qMax(k, c + 1);
    QVector<int> size(k, 0);
    for (int c : clusters)
        if (c >= 0) ++size[c];
    if (std::count_if(size.cbegin(), size.cend(), [](int n) { return n > 0; }) < 2) return Scores::kNone;

    double total = 0.0;
    QVector<double> distance(k);
    for (int i = 0; i < clusters.size(); ++i) {
        const int own = clusters[i];
        if (own < 0 || size[own] == 1) continue;   // noise and single points count as 0
        distance.fill(0.0);
        for (int j = 0; j < clusters.size(); ++j)
            if (clusters[j] >= 0)
                distance[clusters[j]] += std::hypot(points[i].x - points[j].x, points[i].y - points[j].y);
        const double inside = distance[own] / (size[own] - 1);
        double outside = std::numeric_limits<double>::infinity();
        for (int c = 0; c < k; ++c)
            if (c != own && size[c] > 0) outside = qMin(outside, distance[c] / size[c]);
        const double larger = qMax(inside, outside);
        if (larger > 0.0) total += (outside - inside) / larger;
    }
    return total / clusters.size();
}

QString Metrics::formatPlain(double value)
{
    if (std::isnan(value)) return QString::fromUtf8("–");
    if (!std::isfinite(value) || std::abs(value) >= 1e6) return "huge";
    return QString::number(value, 'f', std::abs(value) < 100.0 ? 2 : 0);
}

QString Metrics::formatError(Task task, double value)
{
    if (task == Task::Regression || std::isnan(value)) return formatPlain(value);
    return QString::number(value, 'f', 1) + "%";
}

void Fitting::apply(Learner &learner, const Settings &settings)
{
    for (auto it = settings.constBegin(); it != settings.constEnd(); ++it)
        learner.setParam(it.key(), it.value());
}

void Fitting::runToEnd(Learner &learner)
{
    while (!learner.step()) {}
}

Sweep Fitting::sweep(const QString &key, const Settings &settings, const Dataset &data)
{
    Sweep result;
    const std::unique_ptr<Learner> learner = LearnerRegistry::create(key);
    if (!learner) return result;
    apply(*learner, settings);
    const Learner::Param main = learner->params().first();
    result.param = main.label;
    result.values = main.values;
    for (int i = 0; i < main.values.size(); ++i) {
        learner->setParam(main.key, i);
        learner->attach(data);
        runToEnd(*learner);
        result.scores << Metrics::evaluate(*learner, data);
    }
    return result;
}

double Fitting::measureMs(const QString &key, const Settings &settings, const Dataset &data)
{
    const std::unique_ptr<Learner> learner = LearnerRegistry::create(key);
    if (!learner) return 0.0;
    apply(*learner, settings);
    std::vector<qint64> runs;
    qint64 total = 0;
    QElapsedTimer clock;
    while (int(runs.size()) < kMaxRuns && (runs.empty() || total < kRepeatBudgetNs)) {
        clock.start();
        learner->attach(data);
        runToEnd(*learner);
        runs.push_back(clock.nsecsElapsed());
        total += runs.back();
    }
    std::nth_element(runs.begin(), runs.begin() + runs.size() / 2, runs.end());
    return runs[runs.size() / 2] / 1e6;
}

QString Fitting::formatMs(double ms)
{
    if (ms < 1.0) return QString::fromUtf8("%1 µs").arg(ms * 1000.0, 0, 'f', 0);
    if (ms < 1000.0) return QString("%1 ms").arg(ms, 0, 'f', ms < 100.0 ? 1 : 0);
    return QString("%1 s").arg(ms / 1000.0, 0, 'f', 2);
}
