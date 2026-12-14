#include "randomforest.h"

QVector<Learner::Param> RandomForest::params() const
{
    return {
        {"depth", "Depth", "How deep each tree may grow",
         {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}, {}, 5},
        {"trees", "Trees", "How many trees are averaged",
         {1, 2, 3, 5, 10, 20, 30, 50}, {}, 5},
    };
}

QStringList RandomForest::pseudocode() const
{
    return {"randomForest(points):",
            "  repeat trees times:",
            "    sample = draw n points, with repeats",
            "    tree = grow(sample)",
            task == Task::Regression ? "    // each tree sees other points"
                                     : "    // one random axis per split",
            "    forest.add(tree)",
            "  return average(forest)"};
}

void RandomForest::start()
{
    random = QRandomGenerator(7);
    trees.clear();
    builder = TreeBuilder();
    growing = false;
}

void RandomForest::advance()
{
    if (!growing) {
        QVector<int> sample;
        for (int i = 0; i < points.size(); ++i)
            sample << int(random.bounded(quint32(points.size())));
        TreeBuilder::Options options;
        options.axes = task == Task::Regression ? 1 : 2;
        options.maxDepth = int(paramValue("depth"));
        options.oneAxis = true;
        options.wholeAxis = true;
        builder.start(points, targets(), sample, options, &random);
        growing = true;
        view = Scene();
        for (int row : sample) view.rows << rowOf[row];
        line = 2;
        return;
    }
    if (!builder.step()) {
        showBuilder(builder);
        line = 3;
        return;
    }
    trees << builder.tree;
    rounds = trees.size();
    growing = false;
    view = Scene();
    line = 5;
    if (trees.size() >= int(paramValue("trees"))) {
        line = 6;
        finish();
    }
}

double RandomForest::predict(double x, double y) const
{
    if (trees.isEmpty())
        return builder.tree.nodes.isEmpty() ? Learner::predict(x, y) : builder.tree.predict(x, y);
    double sum = 0.0;
    for (const Tree &t : trees) sum += t.predict(x, y);
    return sum / trees.size();
}

QString RandomForest::modelText() const
{
    return trees.size() == 1 ? QString("1 tree") : QString("%1 trees").arg(trees.size());
}
