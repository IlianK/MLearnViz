#include "gradientboosting.h"

#include <cmath>

QVector<Learner::Param> GradientBoosting::params() const
{
    return {
        {"trees", "Trees", "How many trees are added up. Too many start to learn the noise.",
         {1, 2, 3, 5, 10, 20, 30, 50, 75, 100, 150, 200}, {}, 6},
        {"rate", "Learning rate", "How much of each tree is added",
         {0.05, 0.1, 0.2, 0.3, 0.5, 1.0}, {}, 3},
        {"depth", "Depth", "How deep each tree may grow", {1, 2, 3, 4, 5}, {}, 1},
    };
}

QStringList GradientBoosting::pseudocode() const
{
    return {"gradientBoosting(points):",
            task == Task::Regression ? "  F = average(y)" : "  F = log odds of the orange class",
            "  repeat trees times:",
            task == Task::Regression ? "    left = y - F(x)   // still wrong"
                                     : "    left = y - sigmoid(F(x, y))",
            "    tree = grow a small tree on left",
            "    F += rate * tree",
            task == Task::Regression ? "  return F" : "  return sigmoid(F)"};
}

double GradientBoosting::output(double score) const
{
    return task == Task::Regression ? score : 1.0 / (1.0 + std::exp(-score));
}

void GradientBoosting::start()
{
    trees.clear();
    builder = TreeBuilder();
    wanted = targets();
    rate = paramValue("rate");
    base = 0.0;
    for (double t : wanted) base += t / wanted.size();
    if (task == Task::Classification) {
        const double p = qBound(0.01, base, 0.99);   // all points may be of one class
        base = std::log(p / (1.0 - p));
    }
    scores.fill(base, points.size());
    residuals.fill(0.0, points.size());
    phase = Phase::Residuals;
}

void GradientBoosting::advance()
{
    switch (phase) {
    case Phase::Residuals: {
        for (int i = 0; i < points.size(); ++i) residuals[i] = wanted[i] - output(scores[i]);
        TreeBuilder::Options options;
        options.axes = task == Task::Regression ? 1 : 2;
        options.maxDepth = int(paramValue("depth"));
        options.wholeAxis = true;
        builder.start(points, residuals, allPoints(), options);
        view = Scene();
        view.rows = rowOf;
        view.residuals = residuals;
        line = 3;
        phase = Phase::Grow;
        break;
    }
    case Phase::Grow:
        if (builder.step()) phase = Phase::Add;
        showBuilder(builder);
        line = 4;
        break;

    case Phase::Add:
        if (task == Task::Classification) settleLeaves();
        for (int i = 0; i < points.size(); ++i)
            scores[i] += rate * builder.tree.predict(points[i].x, points[i].y);
        trees << builder.tree;
        rounds = trees.size();
        view = Scene();
        line = 5;
        phase = Phase::Residuals;
        if (trees.size() >= int(paramValue("trees"))) {
            line = 6;
            finish();
        }
        break;
    }
}

// One Newton step per leaf, as the trees add up log odds and not probabilities
void GradientBoosting::settleLeaves()
{
    for (Tree::Node &n : builder.tree.nodes) {
        if (n.axis >= 0) continue;
        double sum = 0.0, weight = 0.0;
        for (int row : n.rows) {
            const double p = output(scores[row]);
            sum += residuals[row];
            weight += p * (1.0 - p);
        }
        n.value = weight < 1e-9 ? 0.0 : qBound(-6.0, sum / weight, 6.0);
    }
}

double GradientBoosting::predict(double x, double y) const
{
    if (points.isEmpty()) return Learner::predict(x, y);
    double score = base;
    for (const Tree &t : trees) score += rate * t.predict(x, y);
    return output(score);
}

QString GradientBoosting::modelText() const
{
    return trees.size() == 1 ? QString("1 tree") : QString("%1 trees").arg(trees.size());
}
