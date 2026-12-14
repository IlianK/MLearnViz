#pragma once
#include "dataset.h"
#include "learners/learner.h"

#include <QHash>
#include <QString>
#include <QVector>
#include <limits>

// How well a model does. Values that don't apply are NaN.
struct Scores {
    static constexpr double kNone = std::numeric_limits<double>::quiet_NaN();

    // Regression: mean squared error. Classification: percent of points on the wrong side.
    double trainError = kNone;
    double testError = kNone;
    // Clustering: -1 to 1, higher means tighter and better separated clusters
    double silhouette = kNone;
    // k-means: average squared distance to the centre
    double spread = kNone;
};

// The chosen setting of every parameter, by key
using Settings = QHash<QString, int>;

namespace Metrics {

Scores evaluate(const Learner &learner, const Dataset &data, bool withSilhouette = true);

// Points without a cluster are left out; NaN with fewer than two clusters
double silhouette(const QVector<Sample> &points, const QVector<int> &clusters);

QString formatError(Task task, double value);   // "1.24" or "8.3%"
QString formatPlain(double value);              // "0.71", "–" if it doesn't apply

}

// The finished model for every value of the complexity setting
struct Sweep {
    QString param;             // label of the setting
    QVector<double> values;
    QVector<Scores> scores;
};

namespace Fitting {

void apply(Learner &learner, const Settings &settings);
void runToEnd(Learner &learner);
Sweep sweep(const QString &key, const Settings &settings, const Dataset &data);

// Real time learning takes in milliseconds, without animation (median of several runs)
double measureMs(const QString &key, const Settings &settings, const Dataset &data);
QString formatMs(double ms);

}
