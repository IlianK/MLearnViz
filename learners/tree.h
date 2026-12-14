#pragma once
#include "dataset.h"
#include "learner.h"

#include <QRandomGenerator>
#include <QRectF>
#include <QVector>

// A finished or growing tree. Each inner node asks "is x (or y) <= at?"
struct Tree {
    struct Node {
        int axis = -1;   // 0 = x, 1 = y, -1 = leaf
        double at = 0.0;
        int left = -1;
        int right = -1;
        double value = 0.0;   // what a leaf predicts
        int depth = 0;
        QRectF box;
        QVector<int> rows;    // the points that ended up here
    };
    QVector<Node> nodes;

    int leafAt(double x, double y) const;
    double predict(double x, double y) const;
    int leafCount() const;
    QVector<Learner::Segment> borders() const;
};

// Grows a tree by trying one split after the other. It minimises the squared
// error, which for 0/1 labels picks the same splits as the Gini impurity.
class TreeBuilder
{
public:
    struct Options {
        int axes = 2;           // regression can only split on x
        int maxDepth = 3;
        int minLeaf = 1;
        bool oneAxis = false;   // look at one random axis per node
        bool wholeAxis = false; // try all splits of an axis in one step
    };
    enum class Event { NewNode, Leaf, Tried, Better, Split };

    void start(const QVector<Sample> &points, const QVector<double> &targets,
               const QVector<int> &rows, const Options &options, QRandomGenerator *random = nullptr);
    bool step();   // true once the tree is complete

    Tree tree;
    Event event = Event::NewNode;
    int splits = 0;

    // What the latest step looked at
    int node = -1;
    int axis = -1;
    double triedAt = 0.0;

private:
    QVector<Sample> points;
    QVector<double> targets;
    Options options;
    QRandomGenerator *random = nullptr;
    QVector<int> queue;

    QVector<int> axes;      // still to look at in this node
    QVector<int> sorted;    // the node's points along the current axis
    int position = 0;
    double leftSum = 0.0, totalSum = 0.0;
    bool scanning = false;
    int bestAxis = -1;
    double bestAt = 0.0, bestGain = 0.0;

    double coordinate(int row, int onAxis) const { return onAxis == 0 ? points[row].x : points[row].y; }
    bool takeNode();
    bool nextAxis();
    bool tryNext();   // false once the axis has no splits left
    void split();
    void addNode(const QVector<int> &rows, int depth, const QRectF &box);
};
