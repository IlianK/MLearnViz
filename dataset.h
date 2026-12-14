#pragma once
#include <QString>
#include <QStringList>
#include <QVector>

enum class Task { Regression, Classification, Clustering };

// Regression predicts y from x, classification predicts the label from x and y,
// clustering only gets positions.
struct Sample {
    double x = 0.0;
    double y = 0.0;
    int label = 0;       // 0 or 1, classification only
    bool test = false;   // held back: never used for learning
};

struct Dataset {
    static constexpr double kWidth = 15.0;
    static constexpr double kHeight = 10.0;
    static constexpr double kTestShare = 0.3;

    Task task = Task::Regression;
    QVector<Sample> samples;

    QVector<int> trainRows() const;
    QVector<int> testRows() const;
};

// Ready-made datasets for each task
namespace Datasets {

QStringList keys(Task task);
QString displayName(const QString &key);

// Same seed, same points. Noise goes from 0 (clean) to 1 (very messy).
Dataset generate(Task task, const QString &key, int count, double noise, quint32 seed);

}
