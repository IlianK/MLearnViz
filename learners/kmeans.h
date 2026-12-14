#pragma once
#include "learner.h"

// Moves k centres until every point belongs to its nearest one
class KMeans : public Learner
{
public:
    QVector<Param> params() const override;
    QString roundName() const override { return "Round"; }
    QString modelText() const override;
    QStringList pseudocode() const override;
    int clusterAt(double x, double y) const override;
    QVector<int> clusters() const override { return assigned; }
    int clusterCount() const override { return centres.size(); }

protected:
    void start() override;
    void advance() override;

private:
    void chooseCentres();

    QVector<QPointF> centres;
    QVector<int> assigned;
    int next = 0;        // the point or centre to handle next
    bool changed = false;
    enum class Phase { Choose, Assign, Move, Check } phase = Phase::Choose;
};
