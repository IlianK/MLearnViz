#include "learnerregistry.h"
#include "dbscan.h"
#include "gradientboosting.h"
#include "kmeans.h"
#include "linearregression.h"
#include "logisticregression.h"
#include "randomforest.h"
#include "treelearner.h"

#include <functional>
#include <vector>

namespace {
struct Entry {
    QString key;
    QString displayName;
    Task task;
    std::function<std::unique_ptr<Learner>()> create;
};

template <class T>
Entry entry(const char *key, const char *displayName, Task task)
{
    return {QString::fromLatin1(key), QString::fromUtf8(displayName), task, [] { return std::make_unique<T>(); }};
}

const std::vector<Entry> &registry()
{
    static const std::vector<Entry> list = {
        entry<LinearRegression>("LinearRegression", "Linear Regression", Task::Regression),
        entry<DecisionTree>("RegressionTree", "Regression Tree", Task::Regression),
        entry<RandomForest>("RegressionForest", "Random Forest", Task::Regression),
        entry<GradientBoosting>("RegressionBoosting", "Gradient Boosting", Task::Regression),
        entry<LogisticRegression>("LogisticRegression", "Logistic Regression", Task::Classification),
        entry<DecisionTree>("DecisionTree", "Decision Tree", Task::Classification),
        entry<RandomForest>("RandomForest", "Random Forest", Task::Classification),
        entry<GradientBoosting>("GradientBoosting", "Gradient Boosting", Task::Classification),
        entry<KMeans>("KMeans", "k-Means", Task::Clustering),
        entry<Dbscan>("DBSCAN", "DBSCAN", Task::Clustering),
    };
    return list;
}

const Entry *find(const QString &key)
{
    for (const Entry &e : registry())
        if (e.key == key) return &e;
    return nullptr;
}
}

QStringList LearnerRegistry::keys(Task task)
{
    QStringList result;
    for (const Entry &e : registry())
        if (e.task == task) result << e.key;
    return result;
}

QString LearnerRegistry::displayName(const QString &key)
{
    const Entry *e = find(key);
    return e ? e->displayName : key;
}

Task LearnerRegistry::task(const QString &key)
{
    const Entry *e = find(key);
    return e ? e->task : Task::Regression;
}

std::unique_ptr<Learner> LearnerRegistry::create(const QString &key)
{
    const Entry *e = find(key);
    return e ? e->create() : nullptr;
}
