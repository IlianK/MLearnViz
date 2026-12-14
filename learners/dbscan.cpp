#include "dbscan.h"

QVector<Learner::Param> Dbscan::params() const
{
    return {
        {"radius", "Radius", "How close points must be to count as neighbours",
         {0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0, 1.2, 1.4, 1.6, 1.8, 2.0, 2.5, 3.0}, {}, 8},
        {"minPoints", "Min. points", "How many points must lie within the radius to grow a cluster",
         {2, 3, 4, 5, 6, 8, 10, 15}, {}, 2},
    };
}

QStringList Dbscan::pseudocode() const
{
    return {"dbscan(points, radius, minPoints):",
            "  for each point that is not visited:",
            "    if neighbours(point) < minPoints:",
            "      mark point as noise   // for now",
            "    else:",
            "      start a new cluster; queue = {point}",
            "      while queue is not empty:",
            "        p = queue.pop(); add p to the cluster",
            "        if neighbours(p) >= minPoints:",
            "          queue.push(neighbours not visited)"};
}

void Dbscan::start()
{
    assigned.fill(kNoCluster, points.size());
    visited.fill(false, points.size());
    queue.clear();
    next = 0;
}

QVector<int> Dbscan::around(int point) const
{
    const double r = paramValue("radius");
    QVector<int> result;
    for (int i = 0; i < points.size(); ++i) {
        const double dx = points[i].x - points[point].x, dy = points[i].y - points[point].y;
        if (dx * dx + dy * dy <= r * r) result << i;
    }
    return result;
}

void Dbscan::advance()
{
    const int enough = int(paramValue("minPoints"));
    int p;
    if (queue.isEmpty()) {
        while (next < points.size() && visited[next]) ++next;
        if (next == points.size()) {
            view = Scene();
            line = 1;
            finish();
            return;
        }
        p = next;
        visited[p] = true;
        if (around(p).size() < enough) {
            assigned[p] = kNoise;
            line = 3;
        } else {
            ++rounds;
            queue << p;
            line = 5;
        }
    } else {
        p = queue.takeFirst();
        assigned[p] = rounds - 1;
        line = 7;
        const QVector<int> near = around(p);
        if (near.size() >= enough) {
            line = 9;
            for (int i : near) {
                if (!visited[i]) {
                    visited[i] = true;
                    queue << i;
                } else if (assigned[i] == kNoise) {
                    assigned[i] = rounds - 1;   // too sparse itself, but at the edge of a cluster
                }
            }
        }
    }
    view.row = rowOf[p];
    view.radius = paramValue("radius");
    view.rows.clear();
    for (int i : queue) view.rows << rowOf[i];
}

QString Dbscan::modelText() const
{
    int noise = 0;
    for (int c : assigned)
        if (c == kNoise) ++noise;
    return QString("%1 %2, %3 noise").arg(rounds).arg(rounds == 1 ? "cluster" : "clusters").arg(noise);
}
