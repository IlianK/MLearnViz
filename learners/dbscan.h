#pragma once
#include "learner.h"

// Grows clusters through dense areas; points in sparse areas are noise
class Dbscan : public Learner
{
public:
    QVector<Param> params() const override;
    QString roundName() const override { return "Cluster"; }
    QString modelText() const override;
    QStringList pseudocode() const override;
    QVector<int> clusters() const override { return assigned; }
    int clusterCount() const override { return rounds; }

protected:
    void start() override;
    void advance() override;

private:
    QVector<int> around(int point) const;   // including the point itself

    QVector<int> assigned;
    QVector<bool> visited;
    QVector<int> queue;
    int next = 0;
};
