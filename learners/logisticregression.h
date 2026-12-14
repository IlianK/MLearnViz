#pragma once
#include "linearmodel.h"

// Predicts the probability of the orange class from a weighted sum
class LogisticRegression : public LinearModel
{
protected:
    QVector<double> features(double x, double y, int degree) const override;
    double output(double sum) const override;
    double target(const Sample &s) const override { return s.label; }
    double curvature() const override { return 0.25; }
    QStringList intro() const override;
    QVector<double> degrees() const override { return {1, 2, 3, 4, 5, 6, 7, 8}; }
    int initialDegree() const override { return 2; }
};
