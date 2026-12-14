#pragma once
#include "treelearner.h"

// Many trees, each grown on its own random sample of the points, then averaged
class RandomForest : public TreeLearner
{
public:
    QVector<Param> params() const override;
    QString roundName() const override { return "Tree"; }
    QString modelText() const override;
    QStringList pseudocode() const override;
    double predict(double x, double y) const override;
    QVector<Segment> borders() const override { return builder.tree.borders(); }
    int memberCount() const override { return trees.size(); }
    double predictMember(int i, double x, double y) const override { return trees[i].predict(x, y); }

protected:
    void start() override;
    void advance() override;

private:
    QRandomGenerator random;
    TreeBuilder builder;
    QVector<Tree> trees;
    bool growing = false;
};
