#include "logisticregression.h"

#include <cmath>

// Every product of powers of x and y whose degrees add up to the limit
QVector<double> LogisticRegression::features(double x, double y, int degree) const
{
    const double u = 2.0 * x / Dataset::kWidth - 1.0;
    const double v = 2.0 * y / Dataset::kHeight - 1.0;
    QVector<double> ofX, ofY, f;
    for (int d = 0; d <= degree; ++d) {
        ofX << legendre(d, u);
        ofY << legendre(d, v);
    }
    f.reserve((degree + 1) * (degree + 2) / 2 - 1);
    for (int total = 1; total <= degree; ++total)
        for (int d = 0; d <= total; ++d) f << ofX[total - d] * ofY[d];
    return f;
}

double LogisticRegression::output(double sum) const
{
    return 1.0 / (1.0 + std::exp(-sum));
}

QStringList LogisticRegression::intro() const
{
    return {"logisticRegression(points):   // prediction = sigmoid(w * features)",
            "  features = powers of x and y up to the degree"};
}
