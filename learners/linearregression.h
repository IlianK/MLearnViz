#pragma once
#include "linearmodel.h"

// Fits a line, or a polynomial curve, by minimising the squared error
class LinearRegression : public LinearModel
{
protected:
    QVector<double> features(double x, double y, int degree) const override;
    double output(double sum) const override { return sum; }
    double target(const Sample &s) const override { return s.y; }
    double curvature() const override { return 1.0; }
    QStringList intro() const override;
    QVector<double> degrees() const override { return {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}; }
    int initialDegree() const override { return 4; }
};
