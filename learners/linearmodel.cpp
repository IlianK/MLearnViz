#include "linearmodel.h"

#include <cmath>

namespace {
constexpr double kMomentum = 0.9;
constexpr double kEnough = 1e-5;   // stop once no weight moves more than this
constexpr double kTooBig = 1e9;    // the weights have blown up
}

QVector<Learner::Param> LinearModel::params() const
{
    return {
        {"degree", "Degree", "Highest power in the polynomial. More makes the model more flexible.",
         degrees(), {}, initialDegree()},
        {"penalty", "Penalty", "Keeps the weights small, which works against overfitting.\n"
                               "Ridge shrinks all of them, lasso sets some to exactly 0.",
         {0, 1, 2}, {"None", "Ridge", "Lasso"}, 0},
        {"strength", "Strength", "How strong the penalty is",
         {0.001, 0.003, 0.01, 0.03, 0.1, 0.3, 1.0}, {}, 3, "penalty"},
        {"rate", "Learning rate", "How far each update goes. Good is the fastest safe choice for these points.",
         {0.0003, 0.3, 4.2}, {"Too small", "Good", "Too big"}, 1},
    };
}

LinearModel::Penalty LinearModel::penalty() const
{
    return Penalty(int(paramValue("penalty")));
}

QStringList LinearModel::pseudocode() const
{
    QStringList code = intro();
    code << "  w = 0"
         << "  repeat:"
         << "    error = prediction - y   // every point"
         << "    slope = average(error * features)";
    if (penalty() == Penalty::Ridge) code << "    slope += strength * w";
    code << "    w += 0.9 * last change - rate * slope";
    if (penalty() == Penalty::Lasso) code << "    move w towards 0 by rate * strength";
    code << "  until w stops changing";
    return code;
}

double LinearModel::legendre(int degree, double u)
{
    double previous = 1.0, current = u;
    if (degree == 0) return 1.0;
    for (int k = 1; k < degree; ++k) {
        const double next = ((2 * k + 1) * u * current - k * previous) / (k + 1);
        previous = current;
        current = next;
    }
    return current * std::sqrt(2.0 * degree + 1.0);
}

void LinearModel::start()
{
    degree = int(paramValue("degree"));
    inputs.clear();
    for (const Sample &s : points)
        inputs << features(s.x, s.y, degree);
    weights.fill(0.0, features(0.0, 0.0, degree).size());
    lastWeights = weights;
    gradient = weights;
    errors.fill(0.0, points.size());
    intercept = lastIntercept = 0.0;
    phase = Phase::Error;
    if (!points.isEmpty())
        rate = paramValue("rate") * largestStep();
}

// Power iteration on the matrix of feature products; its largest eigenvalue
// is the steepest curvature, which limits how far a step may go
double LinearModel::largestStep() const
{
    const int m = weights.size();
    const int n = inputs.size();
    QVector<double> v(m + 1, 1.0);
    double eigenvalue = 1.0;
    for (int round = 0; round < 60; ++round) {
        QVector<double> next(m + 1, 0.0);
        for (const QVector<double> &row : inputs) {
            double sum = v[m];
            for (int j = 0; j < m; ++j) sum += row[j] * v[j];
            for (int j = 0; j < m; ++j) next[j] += row[j] * sum / n;
            next[m] += sum / n;
        }
        double length = 0.0;
        for (double x : next) length += x * x;
        length = std::sqrt(length);
        if (length < 1e-12) break;
        for (double &x : next) x /= length;
        eigenvalue = length;
        v = next;
    }
    const double extra = penalty() == Penalty::Ridge ? paramValue("strength") : 0.0;
    return 1.0 / (1.02 * eigenvalue * curvature() + extra);
}

// Later epochs change less and less, so one step covers more and more of them
void LinearModel::advance()
{
    if (rounds < kSlowEpochs || phase != Phase::Error) {
        work();
        return;
    }
    const int goal = rounds + 1 + rounds / 100;
    do {
        work();
    } while (!isFinished() && (rounds < goal || phase != Phase::Error));
}

void LinearModel::work()
{
    const int m = weights.size();
    const int n = points.size();
    const bool ridge = penalty() == Penalty::Ridge;
    const bool lasso = penalty() == Penalty::Lasso;

    switch (phase) {
    case Phase::Error:
        for (int i = 0; i < n; ++i) {
            const double *f = inputs.at(i).constData(), *w = weights.constData();
            double sum = intercept;
            for (int j = 0; j < m; ++j) sum += w[j] * f[j];
            errors[i] = output(sum) - target(points.at(i));
        }
        line = 4;
        phase = Phase::Gradient;
        break;

    case Phase::Gradient:
        gradient.fill(0.0);
        interceptGradient = 0.0;
        for (int i = 0; i < n; ++i) {
            const double *f = inputs.at(i).constData();
            double *g = gradient.data();
            const double share = errors.at(i) / n;
            for (int j = 0; j < m; ++j) g[j] += share * f[j];
            interceptGradient += share;
        }
        line = 5;
        phase = ridge ? Phase::Penalty : Phase::Update;
        break;

    case Phase::Penalty:
        for (int j = 0; j < m; ++j) gradient[j] += paramValue("strength") * weights[j];
        line = 6;
        phase = Phase::Update;
        break;

    case Phase::Update: {
        change = 0.0;
        for (int j = 0; j < m; ++j) {
            const double next = weights[j] - rate * gradient[j] + kMomentum * (weights[j] - lastWeights[j]);
            lastWeights[j] = weights[j];
            weights[j] = next;
            change = qMax(change, std::abs(next - lastWeights[j]));
        }
        const double next = intercept - rate * interceptGradient + kMomentum * (intercept - lastIntercept);
        lastIntercept = intercept;
        intercept = next;
        change = qMax(change, std::abs(next - lastIntercept));
        line = ridge ? 7 : 6;
        if (lasso) {
            phase = Phase::Shrink;
        } else {
            ++rounds;
            phase = Phase::Check;
        }
        break;
    }

    case Phase::Shrink: {
        const double by = rate * paramValue("strength");
        change = std::abs(intercept - lastIntercept);
        for (int j = 0; j < m; ++j) {
            const double w = weights[j];
            weights[j] = w > by ? w - by : w < -by ? w + by : 0.0;
            change = qMax(change, std::abs(weights[j] - lastWeights[j]));
        }
        line = 7;
        ++rounds;
        phase = Phase::Check;
        break;
    }

    case Phase::Check:
        line = ridge || lasso ? 8 : 7;
        phase = Phase::Error;
        if (!std::isfinite(change) || change > kTooBig) diverged = true;
        if (diverged || change < kEnough || rounds >= kMaxEpochs) finish();
        break;
    }
}

double LinearModel::predict(double x, double y) const
{
    const QVector<double> f = features(x, y, degree);
    if (f.size() != weights.size()) return Learner::predict(x, y);
    double sum = intercept;
    for (int j = 0; j < f.size(); ++j) sum += weights[j] * f[j];
    return output(sum);
}

QString LinearModel::modelText() const
{
    int used = 0;
    for (double w : weights)
        if (w != 0.0) ++used;
    if (penalty() == Penalty::Lasso && rounds > 0)
        return QString("%1 of %2 weights used").arg(used).arg(weights.size());
    return weights.size() == 1 ? QString("1 weight") : QString("%1 weights").arg(weights.size());
}
