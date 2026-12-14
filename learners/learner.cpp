#include "learner.h"

QString Learner::Param::text(int index) const
{
    if (index >= 0 && index < names.size()) return names[index];
    return QString::number(values.value(index), 'g', 4);
}

void Learner::setParam(const QString &key, int index)
{
    for (const Param &p : params())
        if (p.key == key)
            chosen[key] = qBound(0, index, int(p.values.size()) - 1);
}

int Learner::paramIndex(const QString &key) const
{
    const auto it = chosen.constFind(key);
    if (it != chosen.constEnd()) return *it;
    for (const Param &p : params())
        if (p.key == key) return p.initial;
    return 0;
}

double Learner::paramValue(const QString &key) const
{
    for (const Param &p : params())
        if (p.key == key) return p.values[paramIndex(key)];
    return 0.0;
}

void Learner::attach(const Dataset &dataset)
{
    task = dataset.task;
    rowOf = dataset.trainRows();
    points.clear();
    for (int row : rowOf)
        points << dataset.samples[row];
    reset();
}

void Learner::reset()
{
    view = Scene();
    line = -1;
    rounds = 0;
    diverged = false;
    done = points.isEmpty();
    start();
}

bool Learner::step()
{
    if (!done) advance();
    return done;
}

double Learner::predict(double, double) const
{
    return task == Task::Classification ? 0.5 : 0.0;
}

int Learner::clusterAt(double, double) const
{
    return kNoCluster;
}
