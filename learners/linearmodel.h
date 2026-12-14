#pragma once
#include "learner.h"

// Shared part of linear and logistic regression: a weighted sum of polynomial
// features, learned with gradient descent and momentum.
class LinearModel : public Learner
{
public:
    QVector<Param> params() const override;
    QString roundName() const override { return "Epoch"; }
    QString modelText() const override;
    QStringList pseudocode() const override;
    double predict(double x, double y) const override;

    static constexpr int kMaxEpochs = 3000;

protected:
    virtual QVector<double> features(double x, double y, int degree) const = 0;
    virtual double output(double sum) const = 0;       // what the model predicts for a sum
    virtual double target(const Sample &s) const = 0;  // what it should predict
    virtual double curvature() const = 0;              // steepest change of output()
    virtual QStringList intro() const = 0;             // the first two pseudocode lines
    virtual QVector<double> degrees() const = 0;
    virtual int initialDegree() const = 0;

    void start() override;
    void advance() override;

    QVector<double> weights;
    double intercept = 0.0;

    static double legendre(int degree, double u);   // scaled to an average square of 1

private:
    enum class Penalty { None, Ridge, Lasso };
    static constexpr int kSlowEpochs = 30;   // shown line by line, later ones in one go

    enum class Phase { Error, Gradient, Penalty, Update, Shrink, Check };

    Penalty penalty() const;
    void work();                  // one line of the pseudocode
    double largestStep() const;   // 1 / the strongest curvature of the error

    QVector<QVector<double>> inputs;
    QVector<double> errors, gradient, lastWeights;
    double interceptGradient = 0.0, lastIntercept = 0.0;
    int degree = 1;
    double rate = 0.0, change = 0.0;
    Phase phase = Phase::Error;
};
