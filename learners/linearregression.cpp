#include "linearregression.h"

QVector<double> LinearRegression::features(double x, double, int degree) const
{
    const double u = 2.0 * x / Dataset::kWidth - 1.0;
    QVector<double> f;
    f.reserve(degree);
    for (int d = 1; d <= degree; ++d) f << legendre(d, u);
    return f;
}

QStringList LinearRegression::intro() const
{
    return {"linearRegression(points):", "  features = powers of x up to the degree"};
}
