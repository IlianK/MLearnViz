#include "kmeans.h"

#include <QRandomGenerator>
#include <limits>

namespace {
double squaredDistance(const QPointF &a, double x, double y)
{
    return (a.x() - x) * (a.x() - x) + (a.y() - y) * (a.y() - y);
}
}

QVector<Learner::Param> KMeans::params() const
{
    return {
        {"k", "Clusters", "How many groups to look for. The algorithm can't find that out itself.",
         {1, 2, 3, 4, 5, 6, 7, 8, 9, 10}, {}, 2},
        {"start", "First centres", "Spread picks points far away from each other (k-means++).\n"
                                   "Random can get stuck in a bad solution.",
         {0, 1}, {"Spread", "Random"}, 0},
        {"seed", "Attempt", "Another attempt starts from other centres",
         {1, 2, 3, 4, 5, 6, 7, 8}, {}, 0},
    };
}

QStringList KMeans::pseudocode() const
{
    return {"kMeans(points, k):",
            paramIndex("start") == 0 ? "  centres = k points far from each other" : "  centres = k random points",
            "  repeat:",
            "    for each point:",
            "      cluster[point] = nearest(centres)",
            "    for each centre:",
            "      centre = average(its points)",
            "  until no point changes its cluster"};
}

void KMeans::start()
{
    centres.clear();
    assigned.fill(kNoCluster, points.size());
    next = 0;
    changed = false;
    phase = Phase::Choose;
}

void KMeans::chooseCentres()
{
    QRandomGenerator random(quint32(paramValue("seed")) * 7919u);
    const int k = qMin(int(paramValue("k")), int(points.size()));
    QVector<bool> taken(points.size(), false);
    auto take = [&](int i) {
        taken[i] = true;
        centres << QPointF(points[i].x, points[i].y);
    };
    take(int(random.bounded(quint32(points.size()))));
    while (centres.size() < k) {
        // Far points are more likely: their chance grows with the squared distance
        QVector<double> chance(points.size(), 0.0);
        double total = 0.0;
        for (int i = 0; i < points.size(); ++i) {
            if (taken[i]) continue;
            double nearest = std::numeric_limits<double>::infinity();
            for (const QPointF &c : centres)
                nearest = qMin(nearest, squaredDistance(c, points[i].x, points[i].y));
            chance[i] = paramIndex("start") == 0 ? nearest + 1e-9 : 1.0;
            total += chance[i];
        }
        double pick = random.generateDouble() * total;
        int chosen = -1;
        for (int i = 0; i < points.size(); ++i) {
            if (taken[i]) continue;
            chosen = i;
            pick -= chance[i];
            if (pick <= 0.0) break;
        }
        take(chosen);
    }
}

void KMeans::advance()
{
    view.row = -1;
    switch (phase) {
    case Phase::Choose:
        chooseCentres();
        line = 1;
        phase = Phase::Assign;
        break;

    case Phase::Assign: {
        const int c = clusterAt(points[next].x, points[next].y);
        if (assigned[next] != c) changed = true;
        assigned[next] = c;
        view.row = rowOf[next];
        line = 4;
        if (++next == points.size()) {
            next = 0;
            phase = changed ? Phase::Move : Phase::Check;
        }
        break;
    }
    case Phase::Move: {
        QPointF sum;
        int count = 0;
        for (int i = 0; i < points.size(); ++i) {
            if (assigned[i] != next) continue;
            sum += QPointF(points[i].x, points[i].y);
            ++count;
        }
        if (count > 0) centres[next] = sum / count;
        line = 6;
        if (++next == centres.size()) {
            next = 0;
            phase = Phase::Check;
        }
        break;
    }
    case Phase::Check:
        line = 7;
        ++rounds;
        phase = Phase::Assign;
        if (!changed) finish();
        changed = false;
        break;
    }
    view.centres = centres;
}

int KMeans::clusterAt(double x, double y) const
{
    int best = kNoCluster;
    double nearest = std::numeric_limits<double>::infinity();
    for (int c = 0; c < centres.size(); ++c) {
        const double d = squaredDistance(centres[c], x, y);
        if (d < nearest) {
            nearest = d;
            best = c;
        }
    }
    return best;
}

QString KMeans::modelText() const
{
    return centres.size() == 1 ? QString("1 cluster") : QString("%1 clusters").arg(centres.size());
}
