#pragma once
#include "learner.h"
#include "tree.h"

// Shared by everything built from trees: the targets and what to draw
class TreeLearner : public Learner
{
protected:
    QVector<double> targets() const;   // y, or the label
    QVector<int> allPoints() const;
    void showBuilder(const TreeBuilder &builder);   // copies its latest step into the scene
};

// One tree: splits the plane again and again until it fits
class DecisionTree : public TreeLearner
{
public:
    QVector<Param> params() const override;
    QString roundName() const override { return "Split"; }
    QString modelText() const override;
    QStringList pseudocode() const override;
    double predict(double x, double y) const override;
    QVector<Segment> borders() const override { return builder.tree.borders(); }

protected:
    void start() override;
    void advance() override;

private:
    TreeBuilder builder;
};
