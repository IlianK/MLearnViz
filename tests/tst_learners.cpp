#include "dataset.h"
#include "learners/learnerregistry.h"
#include "learners/tree.h"
#include "metrics.h"

#include <QtTest>
#include <algorithm>
#include <cmath>
#include <set>

namespace {

struct Fitted {
    Dataset data;
    std::unique_ptr<Learner> learner;
    Scores scores;
};

Fitted fit(const QString &key, const Dataset &data, const QHash<QString, double> &wanted = {})
{
    Fitted f;
    f.data = data;
    f.learner = LearnerRegistry::create(key);
    for (const Learner::Param &p : f.learner->params())
        if (wanted.contains(p.key)) {
            const int index = p.values.indexOf(wanted[p.key]);
            if (index < 0) qFatal("no such setting");
            f.learner->setParam(p.key, index);
        }
    f.learner->attach(f.data);
    Fitting::runToEnd(*f.learner);
    f.scores = Metrics::evaluate(*f.learner, f.data);
    return f;
}

Fitted fit(const QString &key, const QString &dataset, double noise = 0.3, int count = 100,
           const QHash<QString, double> &wanted = {}, quint32 seed = 5)
{
    return fit(key, Datasets::generate(LearnerRegistry::task(key), dataset, count, noise, seed), wanted);
}

// Solves A x = b with Gaussian elimination and pivoting
QVector<double> solve(QVector<QVector<double>> a, QVector<double> b)
{
    const int n = b.size();
    for (int c = 0; c < n; ++c) {
        int pivot = c;
        for (int r = c + 1; r < n; ++r)
            if (std::abs(a[r][c]) > std::abs(a[pivot][c])) pivot = r;
        std::swap(a[c], a[pivot]);
        std::swap(b[c], b[pivot]);
        for (int r = c + 1; r < n; ++r) {
            const double f = a[r][c] / a[c][c];
            for (int k = c; k < n; ++k) a[r][k] -= f * a[c][k];
            b[r] -= f * b[c];
        }
    }
    for (int r = n - 1; r >= 0; --r) {
        for (int k = r + 1; k < n; ++k) b[r] -= a[r][k] * b[k];
        b[r] /= a[r][r];
    }
    return b;
}

// Smallest possible training error of a polynomial, from the normal equations
double bestPolynomialError(const Dataset &data, int degree)
{
    const int m = degree + 1;
    QVector<QVector<double>> a(m, QVector<double>(m, 0.0));
    QVector<double> b(m, 0.0);
    auto row = [&](const Sample &s) {
        QVector<double> r;
        const double u = 2.0 * s.x / Dataset::kWidth - 1.0;
        for (int d = 0; d < m; ++d) r << std::cos(d * std::acos(qBound(-1.0, u, 1.0)));
        return r;
    };
    for (const Sample &s : data.samples) {
        if (s.test) continue;
        const QVector<double> r = row(s);
        for (int i = 0; i < m; ++i) {
            b[i] += r[i] * s.y;
            for (int j = 0; j < m; ++j) a[i][j] += r[i] * r[j];
        }
    }
    const QVector<double> w = solve(a, b);
    double sum = 0.0;
    int n = 0;
    for (const Sample &s : data.samples) {
        if (s.test) continue;
        const QVector<double> r = row(s);
        double guess = 0.0;
        for (int i = 0; i < m; ++i) guess += w[i] * r[i];
        sum += (guess - s.y) * (guess - s.y);
        ++n;
    }
    return sum / n;
}

double squaredError(const QVector<double> &values)
{
    double mean = 0.0, sum = 0.0;
    for (double v : values) mean += v / values.size();
    for (double v : values) sum += (v - mean) * (v - mean);
    return sum;
}

}

class TestLearners : public QObject
{
    Q_OBJECT
private slots:
    // --- Datasets ---
    void datasets_data();
    void datasets();

    // --- Every algorithm ---
    void everyLearner_data();
    void everyLearner();
    void fewPoints_data() { everyLearner_data(); }
    void fewPoints();
    void ignoresTestPoints_data();
    void ignoresTestPoints();

    // --- Linear models ---
    void linearMatchesExactSolution_data();
    void linearMatchesExactSolution();
    void ridgeMatchesExactSolution();
    void lassoDropsWeights();
    void tooBigRateDiverges();
    void logisticReachesMinimum();

    // --- Trees ---
    void treeFindsBestSplit_data();
    void treeFindsBestSplit();
    void treeRespectsLimits();
    void deepTreeRemembersEverything();
    void forestIsAverageOfTrees();
    void boostingKeepsImproving();
    void boostingMatchesHandCalculation();

    // --- Clustering ---
    void kMeansSettles();
    void dbscanMatchesDefinition_data();
    void dbscanMatchesDefinition();
    void silhouetteByHand();

    // --- What the app wants to show ---
    void overfittingShows();
    void everyTaskIsLearnable();
    void sweepCoversEverySetting();
};

void TestLearners::datasets_data()
{
    QTest::addColumn<int>("task");
    QTest::addColumn<QString>("key");
    for (Task t : {Task::Regression, Task::Classification, Task::Clustering})
        for (const QString &key : Datasets::keys(t))
            QTest::newRow(qPrintable(key)) << int(t) << key;
}

void TestLearners::datasets()
{
    QFETCH(int, task);
    QFETCH(QString, key);
    for (double noise : {0.0, 0.5, 1.0}) {
        const Dataset a = Datasets::generate(Task(task), key, 100, noise, 3);
        const Dataset b = Datasets::generate(Task(task), key, 100, noise, 3);
        QCOMPARE(a.samples.size(), 100);
        QCOMPARE(a.testRows().size(), Task(task) == Task::Clustering ? 0 : 30);
        QCOMPARE(a.trainRows().size() + a.testRows().size(), 100);
        int ones = 0;
        for (int i = 0; i < 100; ++i) {
            const Sample &s = a.samples[i];
            QVERIFY(s.x > 0 && s.x < Dataset::kWidth && s.y > 0 && s.y < Dataset::kHeight);
            QCOMPARE(s.x, b.samples[i].x);
            QCOMPARE(s.test, b.samples[i].test);
            ones += s.label;
        }
        if (Task(task) == Task::Classification) QVERIFY(ones >= 30 && ones <= 70);
        else QCOMPARE(ones, 0);
    }
}

void TestLearners::everyLearner_data()
{
    QTest::addColumn<QString>("key");
    for (Task t : {Task::Regression, Task::Classification, Task::Clustering})
        for (const QString &key : LearnerRegistry::keys(t))
            QTest::newRow(qPrintable(key)) << key;
}

// Every setting on every dataset: ends, highlights real lines and repeats exactly
void TestLearners::everyLearner()
{
    QFETCH(QString, key);
    const Task task = LearnerRegistry::task(key);
    for (const QString &dataset : Datasets::keys(task)) {
        const Dataset data = Datasets::generate(task, dataset, 60, 0.4, 11);
        const auto learner = LearnerRegistry::create(key);
        for (const Learner::Param &p : learner->params()) {
            QVERIFY(p.names.isEmpty() || p.names.size() == p.values.size());
            for (int i = 0; i < p.values.size(); ++i) {
                learner->setParam(p.key, i);
                learner->attach(data);
                const int lines = learner->pseudocode().size();
                int steps = 0;
                while (!learner->step()) {
                    QVERIFY(learner->currentLine() >= 0 && learner->currentLine() < lines);
                    QVERIFY(++steps < 200000);
                }
                QVERIFY(learner->currentLine() >= 0 && learner->currentLine() < lines);
                QVERIFY(learner->round() > 0 || key == "DBSCAN");
                QVERIFY(learner->step());   // stays finished
                const double before = learner->predict(4.2, 3.1);
                const QVector<int> clusters = learner->clusters();
                learner->reset();
                QVERIFY(!learner->isFinished());
                Fitting::runToEnd(*learner);
                QVERIFY(learner->hasDiverged() || before == learner->predict(4.2, 3.1));
                QCOMPARE(learner->clusters(), clusters);
            }
            learner->setParam(p.key, p.initial);
        }
    }
}

// Hand-drawn data can be empty, a single point, or the same point many times
void TestLearners::fewPoints()
{
    QFETCH(QString, key);
    const Task task = LearnerRegistry::task(key);
    QVector<Dataset> cases(5);
    for (Dataset &d : cases) d.task = task;
    Sample s;
    s.x = 4.0;
    s.y = 6.0;
    s.label = 1;
    cases[1].samples << s;
    cases[2].samples << s << s << s << s;
    cases[3].samples << s;
    cases[3].samples[0].test = true;
    cases[4].samples << s;
    s.x = 9.0;
    cases[4].samples << s;
    const auto learner = LearnerRegistry::create(key);
    for (const Dataset &d : cases) {
        for (int i = 0; i < learner->params().first().values.size(); ++i) {
            learner->setParam(learner->params().first().key, i);
            learner->attach(d);
            Fitting::runToEnd(*learner);
            QVERIFY(std::isfinite(learner->predict(1.0, 1.0)));
            learner->clusterAt(1.0, 1.0);
            learner->modelText();
            learner->borders();
            Metrics::evaluate(*learner, d);
        }
    }
}

void TestLearners::ignoresTestPoints_data()
{
    QTest::addColumn<QString>("key");
    for (Task t : {Task::Regression, Task::Classification})
        for (const QString &key : LearnerRegistry::keys(t))
            QTest::newRow(qPrintable(key)) << key;
}

void TestLearners::ignoresTestPoints()
{
    QFETCH(QString, key);
    const Task task = LearnerRegistry::task(key);
    Dataset data = Datasets::generate(task, Datasets::keys(task).first(), 80, 0.4, 2);
    const auto a = fit(key, data);
    for (Sample &s : data.samples)
        if (s.test) {
            s.y = 10.0 - s.y;
            s.label = 1 - s.label;
        }
    const auto b = fit(key, data);
    for (double x = 0.5; x < 15.0; x += 0.7)
        QCOMPARE(a.learner->predict(x, 4.0), b.learner->predict(x, 4.0));
}

void TestLearners::linearMatchesExactSolution_data()
{
    QTest::addColumn<int>("degree");
    for (int d : {1, 2, 3, 5, 8, 12}) QTest::newRow(qPrintable(QString::number(d))) << d;
}

void TestLearners::linearMatchesExactSolution()
{
    QFETCH(int, degree);
    const auto f = fit("LinearRegression", "Wave", 0.3, 100, {{"degree", double(degree)}});
    const double best = bestPolynomialError(f.data, degree);
    QVERIFY2(f.scores.trainError >= best - 1e-9, "better than possible");
    QVERIFY2(f.scores.trainError < best * 1.01 + 1e-6,
             qPrintable(QString("%1 instead of %2 after %3 epochs")
                            .arg(f.scores.trainError).arg(best).arg(f.learner->round())));
}

// With one centred feature, ridge has the solution covariance / (variance + strength)
void TestLearners::ridgeMatchesExactSolution()
{
    const auto f = fit("LinearRegression", "Line", 0.2, 100, {{"degree", 1}, {"penalty", 1}, {"strength", 0.3}});
    double mx = 0, my = 0, xx = 0, xy = 0;
    int n = 0;
    for (const Sample &s : f.data.samples)
        if (!s.test) { mx += s.x; my += s.y; ++n; }
    mx /= n;
    my /= n;
    for (const Sample &s : f.data.samples)
        if (!s.test) { xx += (s.x - mx) * (s.x - mx) / n; xy += (s.x - mx) * (s.y - my) / n; }
    const double scale = 2.0 * std::sqrt(3.0) / Dataset::kWidth;   // position -> feature
    const double slope = xy * scale * scale / (xx * scale * scale + 0.3);
    for (double x : {0.0, 5.0, 15.0})
        QVERIFY(std::abs(f.learner->predict(x, 0) - (my + slope * (x - mx))) < 1e-3);
}

void TestLearners::lassoDropsWeights()
{
    const auto loose = fit("LinearRegression", "Line", 0.2, 100, {{"degree", 10}, {"penalty", 2}, {"strength", 0.001}});
    const auto tight = fit("LinearRegression", "Line", 0.2, 100, {{"degree", 10}, {"penalty", 2}, {"strength", 0.3}});
    const int usedLoose = loose.learner->modelText().section(' ', 0, 0).toInt();
    const int usedTight = tight.learner->modelText().section(' ', 0, 0).toInt();
    QVERIFY2(usedTight >= 1 && usedTight <= 3, qPrintable(tight.learner->modelText()));
    QVERIFY(usedLoose > usedTight);
}

void TestLearners::tooBigRateDiverges()
{
    QVERIFY(fit("LinearRegression", "Line", 0.2, 100, {{"rate", 4.2}}).learner->hasDiverged());
    QVERIFY(!fit("LinearRegression", "Line", 0.2, 100, {{"rate", 0.3}}).learner->hasDiverged());
    const auto slow = fit("LinearRegression", "Line", 0.2, 100, {{"degree", 1}, {"rate", 0.0003}});
    const auto good = fit("LinearRegression", "Line", 0.2, 100, {{"degree", 1}, {"rate", 0.3}});
    QVERIFY(slow.learner->round() > 2 * good.learner->round());
}

// At the minimum, the average error times each feature is 0
void TestLearners::logisticReachesMinimum()
{
    const auto f = fit("LogisticRegression", "Clouds", 0.8, 250, {{"degree", 1}});
    double constant = 0, withX = 0, withY = 0;
    int n = 0;
    for (const Sample &s : f.data.samples) {
        if (s.test) continue;
        const double error = f.learner->predict(s.x, s.y) - s.label;
        constant += error;
        withX += error * s.x;
        withY += error * s.y;
        ++n;
    }
    QVERIFY(std::abs(constant / n) < 1e-3);
    QVERIFY(std::abs(withX / n) < 1e-2);
    QVERIFY(std::abs(withY / n) < 1e-2);
}

void TestLearners::treeFindsBestSplit_data()
{
    QTest::addColumn<QString>("key");
    QTest::addColumn<QString>("dataset");
    QTest::newRow("Wave") << "RegressionTree" << "Wave";
    QTest::newRow("Steps") << "RegressionTree" << "Steps";
    QTest::newRow("Moons") << "DecisionTree" << "Moons";
    QTest::newRow("Clouds") << "DecisionTree" << "Clouds";
}

// A tree of depth 1 must be as good as the best of all possible single splits
void TestLearners::treeFindsBestSplit()
{
    QFETCH(QString, key);
    QFETCH(QString, dataset);
    for (quint32 seed = 1; seed <= 5; ++seed) {
        const auto f = fit(key, dataset, 0.5, 60, {{"depth", 1}}, seed);
        const bool regression = f.data.task == Task::Regression;
        auto valueOf = [&](const Sample &s) { return regression ? s.y : double(s.label); };
        double best = 1e18, actual = 0.0;
        for (int axis = 0; axis < (regression ? 1 : 2); ++axis)
            for (const Sample &cut : f.data.samples) {
                if (cut.test) continue;
                const double at = axis == 0 ? cut.x : cut.y;
                QVector<double> left, right;
                for (const Sample &s : f.data.samples)
                    if (!s.test) ((axis == 0 ? s.x : s.y) <= at ? left : right) << valueOf(s);
                if (!left.isEmpty() && !right.isEmpty())
                    best = qMin(best, squaredError(left) + squaredError(right));
            }
        for (const Sample &s : f.data.samples)
            if (!s.test) actual += std::pow(f.learner->predict(s.x, s.y) - valueOf(s), 2);
        QVERIFY(std::abs(actual - best) < 1e-6);
    }
}

void TestLearners::treeRespectsLimits()
{
    const Dataset data = Datasets::generate(Task::Classification, "Moons", 250, 0.8, 4);
    QVector<double> labels;
    QVector<int> rows;
    for (int i = 0; i < data.samples.size(); ++i) {
        labels << data.samples[i].label;
        rows << i;
    }
    for (int depth : {1, 3, 6})
        for (int minLeaf : {1, 5, 12}) {
            TreeBuilder::Options options;
            options.maxDepth = depth;
            options.minLeaf = minLeaf;
            TreeBuilder slow, fast;
            slow.start(data.samples, labels, rows, options);
            while (!slow.step()) {}
            int inLeaves = 0;
            for (const Tree::Node &n : slow.tree.nodes) {
                QVERIFY(n.depth <= depth);
                QVERIFY(n.rows.size() >= minLeaf);
                for (int row : n.rows) QVERIFY(n.box.contains(data.samples[row].x, data.samples[row].y));
                if (n.axis < 0) inLeaves += n.rows.size();
            }
            QCOMPARE(inLeaves, rows.size());

            options.wholeAxis = true;   // bigger steps, same tree
            fast.start(data.samples, labels, rows, options);
            while (!fast.step()) {}
            QCOMPARE(fast.tree.nodes.size(), slow.tree.nodes.size());
            for (int i = 0; i < fast.tree.nodes.size(); ++i)
                QCOMPARE(fast.tree.nodes[i].at, slow.tree.nodes[i].at);
        }
}

void TestLearners::deepTreeRemembersEverything()
{
    QCOMPARE(fit("DecisionTree", "Moons", 0.8, 100, {{"depth", 12}}).scores.trainError, 0.0);
    QVERIFY(fit("RegressionTree", "Wave", 0.5, 100, {{"depth", 12}}).scores.trainError < 0.05);
}

void TestLearners::forestIsAverageOfTrees()
{
    for (const char *key : {"RandomForest", "RegressionForest"}) {
        const Task task = LearnerRegistry::task(key);
        const auto f = fit(key, Datasets::keys(task).first(), 0.4, 100, {{"trees", 10}});
        QCOMPARE(f.learner->memberCount(), 10);
        std::set<double> different;
        for (double x = 1.0; x < 14.0; x += 1.3) {
            double sum = 0.0;
            for (int i = 0; i < 10; ++i) {
                sum += f.learner->predictMember(i, x, 5.0);
                different.insert(f.learner->predictMember(i, x, 5.0));
            }
            QVERIFY(std::abs(f.learner->predict(x, 5.0) - sum / 10.0) < 1e-12);
        }
        QVERIFY(different.size() > 3);   // the trees really differ
    }
}

void TestLearners::boostingKeepsImproving()
{
    double last = 1e18;
    for (double trees : {1.0, 3.0, 10.0, 30.0, 100.0, 200.0}) {
        const double error = fit("RegressionBoosting", "Wave", 0.4, 100, {{"trees", trees}}).scores.trainError;
        QVERIFY(error < last);
        last = error;
    }
    QVERIFY(fit("GradientBoosting", "Moons", 0.5, 100, {{"trees", 200}}).scores.trainError
            < fit("GradientBoosting", "Moons", 0.5, 100, {{"trees", 1}}).scores.trainError);
}

// Four points, one tree with one split and rate 1: the averages of both halves
void TestLearners::boostingMatchesHandCalculation()
{
    Dataset data;
    data.task = Task::Regression;
    const double xy[4][2] = {{1, 2}, {2, 4}, {10, 7}, {11, 9}};
    for (const auto &p : xy) {
        Sample s;
        s.x = p[0];
        s.y = p[1];
        data.samples << s;
    }
    const auto full = fit("RegressionBoosting", data, {{"trees", 1}, {"rate", 1.0}, {"depth", 1}});
    QCOMPARE(full.learner->predict(1.5, 0), 3.0);
    QCOMPARE(full.learner->predict(10.5, 0), 8.0);
    const auto half = fit("RegressionBoosting", data, {{"trees", 1}, {"rate", 0.5}, {"depth", 1}});
    QCOMPARE(half.learner->predict(1.5, 0), 5.5 + 0.5 * (3.0 - 5.5));
}

// The end state: every point at its nearest centre, every centre the average of its points
void TestLearners::kMeansSettles()
{
    for (double k : {1.0, 3.0, 4.0, 8.0})
        for (double start : {0.0, 1.0})
            for (double seed : {1.0, 2.0, 3.0}) {
                const auto f = fit("KMeans", "Blobs", 0.4, 100, {{"k", k}, {"start", start}, {"seed", seed}});
                const QVector<int> clusters = f.learner->clusters();
                const QVector<QPointF> &centres = f.learner->scene().centres;
                QCOMPARE(centres.size(), int(k));
                QVector<QPointF> sum(centres.size());
                QVector<int> count(centres.size(), 0);
                for (int i = 0; i < clusters.size(); ++i) {
                    const Sample &s = f.data.samples[i];
                    QCOMPARE(clusters[i], f.learner->clusterAt(s.x, s.y));
                    sum[clusters[i]] += QPointF(s.x, s.y);
                    ++count[clusters[i]];
                }
                for (int c = 0; c < centres.size(); ++c) {
                    QVERIFY(count[c] > 0);
                    QVERIFY(std::abs(sum[c].x() / count[c] - centres[c].x()) < 1e-9);
                    QVERIFY(std::abs(sum[c].y() / count[c] - centres[c].y()) < 1e-9);
                }
            }
}

void TestLearners::dbscanMatchesDefinition_data()
{
    QTest::addColumn<QString>("dataset");
    for (const QString &key : Datasets::keys(Task::Clustering)) QTest::newRow(qPrintable(key)) << key;
}

// Core points within reach share a cluster, edge points sit next to a core point of
// their cluster, and the rest is noise
void TestLearners::dbscanMatchesDefinition()
{
    QFETCH(QString, dataset);
    for (double radius : {0.3, 0.6, 1.0, 1.6})
        for (double minPoints : {2.0, 4.0, 8.0}) {
            const auto f = fit("DBSCAN", dataset, 0.3, 100, {{"radius", radius}, {"minPoints", minPoints}});
            const QVector<int> clusters = f.learner->clusters();
            const int n = clusters.size();
            auto close = [&](int a, int b) {
                const Sample &p = f.data.samples[a], &q = f.data.samples[b];
                return std::pow(p.x - q.x, 2) + std::pow(p.y - q.y, 2) <= radius * radius;
            };
            QVector<bool> core(n);
            for (int i = 0; i < n; ++i) {
                int near = 0;
                for (int j = 0; j < n; ++j) near += close(i, j);
                core[i] = near >= minPoints;
            }
            // Group the core points with plain label spreading
            QVector<int> group(n);
            for (int i = 0; i < n; ++i) group[i] = i;
            for (bool moved = true; moved;) {
                moved = false;
                for (int i = 0; i < n; ++i)
                    for (int j = 0; j < n; ++j)
                        if (core[i] && core[j] && close(i, j) && group[j] < group[i]) {
                            group[i] = group[j];
                            moved = true;
                        }
            }
            std::set<int> groups;
            for (int i = 0; i < n; ++i) {
                if (core[i]) {
                    groups.insert(group[i]);
                    QVERIFY(clusters[i] >= 0);
                    for (int j = 0; j < n; ++j)
                        if (core[j]) QCOMPARE(clusters[i] == clusters[j], group[i] == group[j]);
                    continue;
                }
                bool besideAny = false, besideOwn = false;
                for (int j = 0; j < n; ++j)
                    if (core[j] && close(i, j)) {
                        besideAny = true;
                        besideOwn |= clusters[j] == clusters[i];
                    }
                QVERIFY(besideAny ? besideOwn : clusters[i] == Learner::kNoise);
            }
            QCOMPARE(f.learner->clusterCount(), int(groups.size()));
        }
}

void TestLearners::silhouetteByHand()
{
    QVector<Sample> points(4);
    points[0].x = 0;
    points[1].x = 1;
    points[2].x = 5;
    points[3].x = 6;
    // Outer points: 1 - 1/5.5, inner points: 1 - 1/4.5
    const double expected = 1.0 - (1.0 / 5.5 + 1.0 / 4.5) / 2.0;
    QVERIFY(std::abs(Metrics::silhouette(points, {0, 0, 1, 1}) - expected) < 1e-12);
    QVERIFY(std::isnan(Metrics::silhouette(points, {0, 0, 0, 0})));
    QVector<Sample> withNoise = points;
    withNoise << points.first();
    QVERIFY(std::abs(Metrics::silhouette(withNoise, {0, 0, 1, 1, Learner::kNoise}) - expected * 0.8) < 1e-12);
    QVERIFY(std::isnan(Metrics::silhouette(points, {0, 0, Learner::kNoise, Learner::kNoise})));
}

// Averaged over several datasets: more complexity lowers the training error,
// while the test error is lowest in between
void TestLearners::overfittingShows()
{
    struct Case {
        QString learner;
        QString dataset;
        int count;
        double noise;
    };
    const QVector<Case> cases = {
        {"LinearRegression", "Wave", 40, 0.5},   {"RegressionTree", "Wave", 250, 0.8},
        {"RegressionForest", "Wave", 250, 0.8},  {"RegressionBoosting", "Wave", 100, 0.5},
        {"LogisticRegression", "Moons", 100, 0.6}, {"DecisionTree", "Moons", 250, 0.8}};
    QHash<QString, double> worst;
    for (const Case &c : cases) {
        const Task task = LearnerRegistry::task(c.learner);
        const Dataset fresh = Datasets::generate(task, c.dataset, 2000, c.noise, 999);
        const auto learner = LearnerRegistry::create(c.learner);
        const Learner::Param main = learner->params().first();
        QVector<double> train(main.values.size(), 0.0), test = train;
        const int kSeeds = 12;
        for (quint32 seed = 1; seed <= kSeeds; ++seed) {
            const Dataset data = Datasets::generate(task, c.dataset, c.count, c.noise, seed);
            for (int i = 0; i < main.values.size(); ++i) {
                learner->setParam(main.key, i);
                learner->attach(data);
                Fitting::runToEnd(*learner);
                train[i] += Metrics::evaluate(*learner, data).trainError / kSeeds;
                test[i] += Metrics::evaluate(*learner, fresh).testError / kSeeds;
            }
        }
        const double lowest = *std::min_element(test.cbegin(), test.cend());
        QString numbers = c.learner + ":";
        for (int i = 0; i < train.size(); ++i)
            numbers += QString(" %1/%2").arg(train[i], 0, 'f', 2).arg(test[i], 0, 'f', 2);
        QVERIFY2(train.last() < train.first(), qPrintable(numbers));
        QVERIFY2(test.first() > lowest * 1.05 && test.last() > lowest * 1.05, qPrintable(numbers));
        QVERIFY2(test.last() > train.last(), qPrintable(numbers));
        worst[c.learner] = test.last();
    }
    QVERIFY(worst["RegressionForest"] < 0.9 * worst["RegressionTree"]);   // averaging helps
}

void TestLearners::everyTaskIsLearnable()
{
    QVERIFY(fit("LinearRegression", "Line", 0.2, 250).scores.testError < 0.5);
    QVERIFY(fit("RegressionTree", "Steps", 0.1, 250).scores.testError < 0.5);
    QVERIFY(fit("LogisticRegression", "Clouds", 0.2, 250).scores.testError < 10.0);
    QVERIFY(fit("LogisticRegression", "Circles", 0.1, 250, {{"degree", 2}}).scores.testError < 5.0);
    QVERIFY(fit("RandomForest", "Moons", 0.2, 250).scores.testError < 8.0);
    QVERIFY(fit("GradientBoosting", "Spirals", 0.1, 250, {{"trees", 100}, {"depth", 4}}).scores.testError < 15.0);
    double best = -1.0;   // single attempts can get stuck
    for (double seed : {1.0, 2.0, 3.0})
        best = qMax(best, fit("KMeans", "Blobs", 0.2, 100, {{"k", 4}, {"seed", seed}}).scores.silhouette);
    QVERIFY(best > 0.7);
    QCOMPARE(fit("DBSCAN", "Rings", 0.1, 250).learner->clusterCount(), 2);
    QCOMPARE(fit("DBSCAN", "MoonGroups", 0.1, 250).learner->clusterCount(), 2);
}

void TestLearners::sweepCoversEverySetting()
{
    QElapsedTimer clock;
    for (Task t : {Task::Regression, Task::Classification, Task::Clustering})
        for (const QString &key : LearnerRegistry::keys(t)) {
            const Dataset data = Datasets::generate(t, Datasets::keys(t).first(), 250, 0.5, 1);
            clock.start();
            const Sweep sweep = Fitting::sweep(key, {}, data);
            const qint64 ms = clock.elapsed();
            QCOMPARE(sweep.scores.size(), sweep.values.size());
            qInfo("%s: whole sweep %lld ms, one run %s", qPrintable(key), (long long)ms,
                  qPrintable(Fitting::formatMs(Fitting::measureMs(key, {}, data))));
        }
}

QTEST_APPLESS_MAIN(TestLearners)
#include "tst_learners.moc"
