#pragma once
#include <QColor>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

// A small line chart. The x axis is either a range (optionally logarithmic) or
// a list of named places that can be clicked.
class ChartView : public QWidget
{
    Q_OBJECT
public:
    struct Line {
        QString name;
        QColor color;
        QVector<QPointF> points;   // with places: x is the index of the place
    };

    explicit ChartView(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void setLines(const QVector<Line> &lines);
    void setPlaces(const QStringList &names);   // empty = a normal range
    void setMarker(int place);                  // -1 = none
    void setLogarithmic(bool on);
    void setCut(double times);                  // cut off values above this many times the lowest
    void setHint(const QString &text);          // shown while there is nothing to draw

    QSize sizeHint() const override { return QSize(300, 150); }

signals:
    void placeClicked(int place);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    QString title;
    QString hint;
    QVector<Line> lines;
    QStringList places;
    int marker = -1;
    bool logarithmic = false;
    double cut = 5.0;

    QRectF area() const;
    double xOf(double x, double low, double high) const;   // 0 to 1
    int placeAt(const QPointF &pos) const;
};
