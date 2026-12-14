#include "treelearner.h"

#include <numeric>

QVector<double> TreeLearner::targets() const
{
    QVector<double> t;
    for (const Sample &s : points) t << (task == Task::Regression ? s.y : double(s.label));
    return t;
}

QVector<int> TreeLearner::allPoints() const
{
    QVector<int> rows(points.size());
    std::iota(rows.begin(), rows.end(), 0);
    return rows;
}

void TreeLearner::showBuilder(const TreeBuilder &builder)
{
    view.rows.clear();
    view.splitAxis = builder.axis;
    view.splitAt = builder.triedAt;
    if (builder.node < 0) return;
    const Tree::Node &n = builder.tree.nodes[builder.node];
    view.box = n.box;
    for (int row : n.rows) view.rows << rowOf[row];
}

QVector<Learner::Param> DecisionTree::params() const
{
    return {
        {"depth", "Depth", "How many splits may follow each other. A deep tree can remember every single point.",
         {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}, {}, 2},
        {"minLeaf", "Points per leaf", "A split must leave at least this many points on both sides",
         {1, 2, 3, 5, 8, 12, 20}, {}, 0},
    };
}

QStringList DecisionTree::pseudocode() const
{
    const QString spread = task == Task::Regression ? "squaredError" : "impurity";
    return {"decisionTree(points):",
            "  queue = {all points}",
            "  while queue is not empty:",
            "    node = queue.pop()",
            "    node predicts average(its points)",
            "    if too deep or nothing to gain: continue",
            "    for each possible split:",
            QString("      score = %1(left) + %1(right)").arg(spread),
            "      if score < best: best = split",
            "    queue.push(left, right) of best"};
}

void DecisionTree::start()
{
    TreeBuilder::Options options;
    options.axes = task == Task::Regression ? 1 : 2;
    options.maxDepth = int(paramValue("depth"));
    options.minLeaf = int(paramValue("minLeaf"));
    builder.start(points, targets(), allPoints(), options);
}

void DecisionTree::advance()
{
    const bool complete = builder.step();
    showBuilder(builder);
    rounds = builder.splits;
    switch (builder.event) {
    case TreeBuilder::Event::NewNode: line = 3; break;
    case TreeBuilder::Event::Leaf:    line = 5; break;
    case TreeBuilder::Event::Tried:   line = 7; break;
    case TreeBuilder::Event::Better:  line = 8; break;
    case TreeBuilder::Event::Split:   line = 9; break;
    }
    if (complete) finish();
}

double DecisionTree::predict(double x, double y) const
{
    return points.isEmpty() ? Learner::predict(x, y) : builder.tree.predict(x, y);
}

QString DecisionTree::modelText() const
{
    const int leaves = builder.tree.leafCount();
    return leaves == 1 ? QString("1 leaf") : QString("%1 leaves").arg(leaves);
}
