#pragma once
#include "dataset.h"

#include <QHash>
#include <QPointF>
#include <QRectF>
#include <QStringList>
#include <QVector>

// A learning algorithm that runs one small step at a time, so it can be animated.
// It only ever sees the training points.
class Learner
{
public:
    // A setting with a fixed list of values; the app shows it as a slider
    struct Param {
        QString key;
        QString label;
        QString tip;
        QVector<double> values;
        QStringList names;   // shown instead of the numbers, if given
        int initial = 0;     // index into values
        QString needs = {};  // only matters if this other setting isn't at its first value

        QString text(int index) const;
    };

    // What the latest step worked on, for drawing. Rows refer to the dataset.
    struct Scene {
        int row = -1;                 // the point being looked at
        QVector<int> rows;            // the points involved
        QRectF box;                   // the region being split
        int splitAxis = -1;           // 0 = x, 1 = y, -1 = none
        double splitAt = 0.0;
        double radius = 0.0;          // around the current point
        QVector<QPointF> centres;
        QVector<double> residuals;    // boosting: what is left to learn, per entry of rows
    };

    struct Segment {
        QPointF from;
        QPointF to;
    };

    static constexpr int kNoCluster = -1;   // not assigned yet
    static constexpr int kNoise = -2;

    virtual ~Learner() = default;

    virtual QStringList pseudocode() const = 0;
    virtual QVector<Param> params() const = 0;   // the first one sets the complexity
    virtual QString roundName() const = 0;       // "Epoch", "Split", "Tree", "Round"
    virtual QString modelText() const = 0;       // e.g. "7 leaves"

    void setParam(const QString &key, int index);
    int paramIndex(const QString &key) const;
    double paramValue(const QString &key) const;

    void attach(const Dataset &dataset);   // also resets
    void reset();
    bool step();   // true once learning is done

    bool isFinished() const { return done; }
    bool hasDiverged() const { return diverged; }
    int round() const { return rounds; }
    int currentLine() const { return line; }
    const Scene &scene() const { return view; }

    // Regression: the predicted y at x. Classification: the probability of label 1.
    virtual double predict(double x, double y) const;
    // Clustering: which cluster a place belongs to, and the cluster of every point
    virtual int clusterAt(double x, double y) const;
    virtual QVector<int> clusters() const { return {}; }
    virtual int clusterCount() const { return 0; }

    // Borders inside the model worth drawing, and the single models of an ensemble
    virtual QVector<Segment> borders() const { return {}; }
    virtual int memberCount() const { return 0; }
    virtual double predictMember(int, double x, double y) const { return predict(x, y); }

protected:
    virtual void start() = 0;     // reset to the state before the first step
    virtual void advance() = 0;   // one small step; calls finish() at the end
    void finish() { done = true; }

    Task task = Task::Regression;
    QVector<Sample> points;   // training points only
    QVector<int> rowOf;       // training point -> dataset row
    Scene view;
    int line = -1;
    int rounds = 0;
    bool diverged = false;

private:
    QHash<QString, int> chosen;
    bool done = false;
};
