#include "dataset.h"

#include <QRandomGenerator>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <functional>
#include <numeric>
#include <vector>

namespace {
constexpr double kEdge = 0.15;   // points stay this far from the border

class Random
{
public:
    explicit Random(quint32 seed) : gen(seed) {}
    double uniform(double from, double to) { return from + (to - from) * gen.generateDouble(); }
    int index(int n) { return int(gen.bounded(quint32(n))); }
    double normal(double sd)   // Box-Muller
    {
        const double u = 1.0 - gen.generateDouble();
        return sd * std::sqrt(-2.0 * std::log(u)) * std::cos(2.0 * M_PI * gen.generateDouble());
    }

private:
    QRandomGenerator gen;
};

struct Entry {
    QString key;
    QString name;
    Task task;
    // Makes the i-th of n points
    std::function<Sample(int i, int n, double noise, Random &random)> make;
};

Sample at(double x, double y, int label = 0)
{
    Sample s;
    s.x = x;
    s.y = y;
    s.label = label;
    return s;
}

Entry regression(const char *key, const char *name, double (*f)(double))
{
    return {key, name, Task::Regression, [f](int, int, double noise, Random &r) {
                const double x = r.uniform(0.3, Dataset::kWidth - 0.3);
                return at(x, f(x) + r.normal(0.1 + 1.6 * noise));
            }};
}

Sample around(double cx, double cy, double sd, Random &r, int label = 0)
{
    return at(cx + r.normal(sd), cy + r.normal(sd), label);
}

Sample onRing(double radius, double sd, Random &r, int label)
{
    const double angle = r.uniform(0.0, 2.0 * M_PI);
    const double d = radius + r.normal(sd);
    return at(7.5 + d * std::cos(angle), 5.0 + d * std::sin(angle), label);
}

Sample onMoon(int moon, double sd, Random &r)
{
    const double angle = r.uniform(0.0, M_PI);
    const double x = moon == 0 ? 5.9 + 3.2 * std::cos(angle) : 9.1 - 3.2 * std::cos(angle);
    const double y = moon == 0 ? 4.2 + 3.2 * std::sin(angle) : 5.8 - 3.2 * std::sin(angle);
    return at(x + r.normal(sd), y + r.normal(sd), moon);
}

const std::vector<Entry> &entries()
{
    static const std::vector<Entry> list = {
        regression("Wave", "Wave", [](double x) { return 5.0 + 2.8 * std::sin(x * 0.75); }),
        regression("Line", "Line", [](double x) { return 2.0 + 0.4 * x; }),
        regression("Curve", "Curve", [](double x) { return 2.0 + 0.11 * (x - 7.5) * (x - 7.5); }),
        regression("Steps", "Steps", [](double x) { return x < 4.0 ? 2.5 : x < 8.0 ? 7.0 : x < 11.5 ? 4.0 : 8.0; }),

        {"Moons", "Two moons", Task::Classification,
         [](int i, int, double noise, Random &r) { return onMoon(i % 2, 0.15 + 1.3 * noise, r); }},
        {"Clouds", "Two clouds", Task::Classification,
         [](int i, int, double noise, Random &r) {
             const double sd = 0.7 + 1.8 * noise;
             return i % 2 == 0 ? around(5.0, 3.6, sd, r, 0) : around(10.0, 6.4, sd, r, 1);
         }},
        {"Circles", "Circles", Task::Classification,
         [](int i, int, double noise, Random &r) {
             return onRing(i % 2 == 0 ? 3.7 : 1.3, 0.15 + 1.1 * noise, r, i % 2);
         }},
        {"Checkerboard", "Checkerboard", Task::Classification,
         [](int, int, double noise, Random &r) {
             const double x = r.uniform(2.8, 12.2), y = r.uniform(0.3, 9.7);
             const double sd = 0.9 * noise;
             return at(x + r.normal(sd), y + r.normal(sd), (x < 7.5) == (y < 5.0) ? 1 : 0);
         }},
        {"Spirals", "Spirals", Task::Classification,
         [](int i, int n, double noise, Random &r) {
             const double t = std::sqrt((i / 2 + 0.5) / qMax(1.0, n / 2.0));
             const double angle = t * 2.6 * M_PI + (i % 2) * M_PI;
             const double sd = 0.05 + 0.6 * noise;
             return at(7.5 + 4.5 * t * std::cos(angle) + r.normal(sd),
                       5.0 + 4.5 * t * std::sin(angle) + r.normal(sd), i % 2);
         }},

        {"Blobs", "Four groups", Task::Clustering,
         [](int i, int, double noise, Random &r) {
             static const double c[4][2] = {{3.2, 2.8}, {6.4, 7.4}, {9.4, 3.0}, {12.4, 7.2}};
             return around(c[i % 4][0], c[i % 4][1], 0.35 + 1.2 * noise, r);
         }},
        {"Uneven", "Uneven groups", Task::Clustering,
         [](int i, int, double noise, Random &r) {
             const double spread = 0.6 + noise;
             if (i % 10 < 6) return around(4.6, 5.0, 1.5 * spread, r);
             return i % 10 < 8 ? around(11.2, 7.4, 0.45 * spread, r) : around(11.4, 3.0, 0.45 * spread, r);
         }},
        {"MoonGroups", "Two moons", Task::Clustering,
         [](int i, int, double noise, Random &r) { return onMoon(i % 2, 0.1 + 0.9 * noise, r); }},
        {"Rings", "Rings", Task::Clustering,
         [](int i, int, double noise, Random &r) {
             return onRing(i % 4 == 0 ? 1.0 : 3.9, 0.1 + 0.7 * noise, r, 0);
         }},
        {"Random", "No groups", Task::Clustering,
         [](int, int, double, Random &r) { return at(r.uniform(0.3, 14.7), r.uniform(0.3, 9.7)); }},
    };
    return list;
}
}

QVector<int> Dataset::trainRows() const
{
    QVector<int> rows;
    for (int i = 0; i < samples.size(); ++i)
        if (!samples[i].test) rows << i;
    return rows;
}

QVector<int> Dataset::testRows() const
{
    QVector<int> rows;
    for (int i = 0; i < samples.size(); ++i)
        if (samples[i].test) rows << i;
    return rows;
}

QStringList Datasets::keys(Task task)
{
    QStringList result;
    for (const Entry &e : entries())
        if (e.task == task) result << e.key;
    return result;
}

QString Datasets::displayName(const QString &key)
{
    for (const Entry &e : entries())
        if (e.key == key) return e.name;
    return key;
}

Dataset Datasets::generate(Task task, const QString &key, int count, double noise, quint32 seed)
{
    Dataset data;
    data.task = task;
    for (const Entry &e : entries()) {
        if (e.key != key || e.task != task) continue;
        Random random(seed);
        for (int i = 0; i < count; ++i) {
            Sample s = e.make(i, count, noise, random);
            s.x = qBound(kEdge, s.x, Dataset::kWidth - kEdge);
            s.y = qBound(kEdge, s.y, Dataset::kHeight - kEdge);
            if (task != Task::Classification) s.label = 0;
            data.samples << s;
        }
        if (task == Task::Clustering) break;   // nothing to test against

        std::vector<int> order(count);
        std::iota(order.begin(), order.end(), 0);
        for (int i = count - 1; i > 0; --i)
            std::swap(order[i], order[random.index(i + 1)]);
        for (int i = 0; i < qRound(count * Dataset::kTestShare); ++i)
            data.samples[order[i]].test = true;
    }
    return data;
}
