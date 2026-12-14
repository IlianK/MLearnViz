#pragma once
#include "treelearner.h"

// Small trees in a row, each one fitted to what the ones before it got wrong
class GradientBoosting : public TreeLearner
{
public:
    QVector<Param> params() const override;
    QString roundName() const override { return "Tree"; }
    QString modelText() const override;
    QStringList pseudocode() const override;
    double predict(double x, double y) const override;
    QVector<Segment> borders() const override { return builder.tree.borders(); }

protected:
    void start() override;
    void advance() override;

private:
    double output(double score) const;
    void settleLeaves();   // classification: turns leaf averages into log odds

    TreeBuilder builder;
    QVector<Tree> trees;
    QVector<double> wanted, scores, residuals;
    double base = 0.0, rate = 0.1;
    enum class Phase { Residuals, Grow, Add } phase = Phase::Residuals;
};
