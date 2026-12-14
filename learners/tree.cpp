#include "tree.h"

#include <algorithm>
#include <limits>

int Tree::leafAt(double x, double y) const
{
    int i = 0;
    while (nodes[i].axis >= 0)
        i = (nodes[i].axis == 0 ? x : y) <= nodes[i].at ? nodes[i].left : nodes[i].right;
    return i;
}

double Tree::predict(double x, double y) const
{
    return nodes.isEmpty() ? 0.0 : nodes[leafAt(x, y)].value;
}

int Tree::leafCount() const
{
    return int(std::count_if(nodes.cbegin(), nodes.cend(), [](const Node &n) { return n.axis < 0; }));
}

QVector<Learner::Segment> Tree::borders() const
{
    QVector<Learner::Segment> lines;
    for (const Node &n : nodes) {
        if (n.axis == 0)
            lines << Learner::Segment{{n.at, n.box.top()}, {n.at, n.box.bottom()}};
        else if (n.axis == 1)
            lines << Learner::Segment{{n.box.left(), n.at}, {n.box.right(), n.at}};
    }
    return lines;
}

void TreeBuilder::start(const QVector<Sample> &allPoints, const QVector<double> &allTargets,
                        const QVector<int> &rows, const Options &treeOptions, QRandomGenerator *generator)
{
    points = allPoints;
    targets = allTargets;
    options = treeOptions;
    random = generator;
    tree.nodes.clear();
    queue.clear();
    splits = 0;
    node = axis = -1;
    scanning = false;
    addNode(rows, 0, QRectF(0, 0, Dataset::kWidth, Dataset::kHeight));
    queue << 0;
}

void TreeBuilder::addNode(const QVector<int> &rows, int depth, const QRectF &box)
{
    Tree::Node n;
    n.rows = rows;
    n.depth = depth;
    n.box = box;
    for (int row : rows) n.value += targets[row] / rows.size();
    tree.nodes << n;
}

bool TreeBuilder::step()
{
    if (!scanning) {
        if (queue.isEmpty()) return true;
        node = queue.takeFirst();
        axis = -1;
        scanning = takeNode();
        event = scanning ? Event::NewNode : Event::Leaf;
        return !scanning && queue.isEmpty();
    }

    while (axis < 0 || !tryNext()) {
        if (nextAxis()) continue;
        scanning = false;
        axis = -1;
        if (bestAxis < 0) {   // every point has the same position
            event = Event::Leaf;
            return queue.isEmpty();
        }
        split();
        return false;
    }
    if (options.wholeAxis) {
        const bool better = event == Event::Better;
        bool anyBetter = better;
        while (tryNext()) anyBetter |= event == Event::Better;
        event = anyBetter ? Event::Better : Event::Tried;
        if (bestAxis == axis) triedAt = bestAt;
    }
    return false;
}

// False if the node stays a leaf
bool TreeBuilder::takeNode()
{
    const Tree::Node &n = tree.nodes[node];
    bestAxis = -1;
    bestGain = -std::numeric_limits<double>::infinity();
    if (n.depth >= options.maxDepth || n.rows.size() < 2 * options.minLeaf || n.rows.size() < 2)
        return false;
    const bool pure = std::all_of(n.rows.cbegin(), n.rows.cend(), [&](int row) {
        return qAbs(targets[row] - targets[n.rows.first()]) < 1e-12;
    });
    if (pure) return false;

    axes.clear();
    for (int a = 0; a < options.axes; ++a) axes << a;
    if (options.oneAxis && random && axes.size() > 1 && random->bounded(2) == 1)
        std::swap(axes[0], axes[1]);
    return true;
}

bool TreeBuilder::nextAxis()
{
    // With one random axis per node, the other is only used if the first had no split
    if (axes.isEmpty() || (options.oneAxis && bestAxis >= 0)) return false;
    axis = axes.takeFirst();
    sorted = tree.nodes[node].rows;
    std::sort(sorted.begin(), sorted.end(), [this](int a, int b) {
        const double ca = coordinate(a, axis), cb = coordinate(b, axis);
        return ca != cb ? ca < cb : a < b;
    });
    position = 0;
    leftSum = totalSum = 0.0;
    for (int row : sorted) totalSum += targets[row];
    return true;
}

bool TreeBuilder::tryNext()
{
    const int n = sorted.size();
    while (position < n - 1) {
        leftSum += targets[sorted[position]];
        ++position;
        const double here = coordinate(sorted[position - 1], axis);
        const double next = coordinate(sorted[position], axis);
        if (next <= here || position < options.minLeaf || n - position < options.minLeaf) continue;

        // Maximising this is the same as minimising the squared error of both sides
        const double rightSum = totalSum - leftSum;
        const double gain = leftSum * leftSum / position + rightSum * rightSum / (n - position);
        triedAt = (here + next) / 2.0;
        event = Event::Tried;
        if (gain > bestGain + 1e-12) {
            bestGain = gain;
            bestAxis = axis;
            bestAt = triedAt;
            event = Event::Better;
        }
        return true;
    }
    return false;
}

void TreeBuilder::split()
{
    QVector<int> leftRows, rightRows;
    for (int row : tree.nodes[node].rows)
        (coordinate(row, bestAxis) <= bestAt ? leftRows : rightRows) << row;

    QRectF leftBox = tree.nodes[node].box, rightBox = leftBox;
    if (bestAxis == 0) {
        leftBox.setRight(bestAt);
        rightBox.setLeft(bestAt);
    } else {
        leftBox.setBottom(bestAt);
        rightBox.setTop(bestAt);
    }
    const int depth = tree.nodes[node].depth + 1;
    const int first = tree.nodes.size();
    addNode(leftRows, depth, leftBox);
    addNode(rightRows, depth, rightBox);
    tree.nodes[node].axis = bestAxis;
    tree.nodes[node].at = bestAt;
    tree.nodes[node].left = first;
    tree.nodes[node].right = first + 1;
    queue << first << first + 1;
    axis = bestAxis;
    triedAt = bestAt;
    ++splits;
    event = Event::Split;
}
