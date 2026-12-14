#pragma once
#include "dataset.h"
#include "learners/learner.h"
#include "metrics.h"

#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QPolygonF>
#include <QWidget>
#include <memory>

class QTimer;

// Colours of the plot, shared with the charts and the legend
namespace Palette {
const QColor kBackground(30, 32, 40);
const QColor kPlane(42, 45, 57);
const QColor kGrid(54, 58, 72);
const QColor kBlue(96, 178, 255);
const QColor kOrange(255, 165, 70);
const QColor kModel(250, 205, 80);
const QColor kCurrent(235, 80, 80);
const QColor kBest(70, 200, 110);
const QColor kNoise(130, 136, 152);
const QColor kTrain(96, 178, 255);
const QColor kTest(220, 135, 235);
QColor cluster(int index);
}

// Draws the points and what the attached algorithm has learned so far, and
// animates it step by step. Click to add points, drag to move them.
class PlotView : public QWidget
{
    Q_OBJECT
public:
    enum class Brush { Blue, Orange, Eraser };   // Blue also draws points without a class

    struct HistoryPoint {
        int round;
        Scores scores;
    };

    explicit PlotView(QWidget *parent = nullptr);
    ~PlotView() override;

    // The points
    void generate(const QString &datasetKey);
    void setCount(int count);
    void setNoise(double noise);
    void clearPoints();
    void setBrush(Brush b) { brush = b; }
    const Dataset &dataset() const { return data; }
    QString datasetKey() const { return sourceKey; }

    // The algorithm. Each one keeps its settings, each task keeps its points.
    void chooseLearner(const QString &key);
    void changeSetting(const QString &param, int index);
    Settings settingsOf(const QString &key) const { return allSettings.value(key); }
    QHash<QString, Settings> settings() const { return allSettings; }
    const Learner &learner() const { return *algo; }
    QString learnerKey() const { return key; }
    Task task() const { return data.task; }

    void play();
    void pause();
    void stepOnce();
    void restart();
    void setStepsPerSecond(double sps);
    void setRightInset(int px);   // space covered by an overlay

    // Race lanes: read-only views of shared points, stepped by the race clock
    void setLaneMode();
    void setShared(const Dataset &dataset, const QHash<QString, Settings> &settings);
    bool advance(int steps);

    bool isRunning() const { return running; }
    bool isFinished() const { return algo->isFinished(); }
    const Scores &scores() const { return current; }
    const QVector<HistoryPoint> &history() const { return past; }
    bool hasTrainingTime() const { return timeReady; }
    double trainingMs() const { return timeMs; }

signals:
    void learnerChanged();    // another algorithm, or another pseudocode
    void dataChanged();       // the points or settings differ: old results are void
    void runningChanged(bool running);
    void codeLineChanged(int line);
    void progressed();        // scores() and history() have new values
    void trainingTimeChanged(const QString &text);
    void finished(const QString &summary);
    void message(const QString &text);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    enum class Drag { None, Add, Move, Erase };
    struct Stored {
        Dataset data;
        QString sourceKey;
    };

    Dataset data;
    QString sourceKey;
    QHash<int, Stored> stored;   // the points of the other tasks
    int count = 100;
    double noise = 0.4;

    QString key;
    std::unique_ptr<Learner> algo;
    QHash<QString, Settings> allSettings;

    QTimer *timer = nullptr;
    QTimer *measureDelay = nullptr;
    bool running = false;
    double stepsPerSecond = 300.0;
    double stepBudget = 0.0;
    QElapsedTimer frameClock;
    int rightInset = 0;
    bool laneMode = false;

    Scores current;
    QVector<HistoryPoint> past;
    double timeMs = 0.0;
    bool timeReady = false;

    Brush brush = Brush::Blue;
    Drag drag = Drag::None;
    int grabbed = -1;
    int hovered = -1;
    QPointF lastAdded;

    // The learned model as a picture, redrawn only when the model changes
    QImage surface;
    QVector<QPolygonF> contour;
    QPolygonF curve;
    QVector<QPolygonF> memberCurves;
    bool modelDirty = true;
    QElapsedTimer modelClock;

    void createLearner();
    void restartLearning(bool keepFinished);
    void refit();   // learns everything at once, without animation
    void record();
    void setRunning(bool on);
    void onTick();
    void afterSteps(bool done);
    void scheduleMeasure();
    void pointsEdited();
    QString summary() const;

    QRectF plane() const;
    double scale() const;
    QPointF toScreen(double x, double y) const;
    QPointF toPlane(const QPointF &pos) const;
    int pointAt(const QPointF &pos) const;
    bool addPoint(const QPointF &pos);
    void erase(const QPointF &pos);

    void updateModel();
    void traceContour(const QVector<double> &values, int columns, int rows, double cell);
    void paintModel(QPainter &p);
    void paintScene(QPainter &p);
    void paintPoints(QPainter &p);
};
