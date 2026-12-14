#pragma once
#include "dataset.h"
#include "metrics.h"

#include <QElapsedTimer>
#include <QVector>
#include <QWidget>

class ParamPanel;
class PlotView;
class QComboBox;
class QGridLayout;
class QLabel;
class QTimer;

// Algorithms racing on the same points. One clock gives every lane the same
// number of steps per frame.
class RaceView : public QWidget
{
    Q_OBJECT
public:
    enum class Mode {
        Duel,   // two lanes, each with its own algorithm and complexity
        Grid    // every algorithm of the current task
    };
    enum class Metric { TestError, TrainError, Silhouette, TrainingTime };

    explicit RaceView(Mode mode, QWidget *parent = nullptr);

    static QVector<Metric> metrics(Task task);
    static QString metricName(Metric m);

    void setShared(const Dataset &data, const QHash<QString, Settings> &settings);
    void setMetric(Metric m);
    void play();
    void pause();
    void stepOnce();
    void restart();
    void setStepsPerSecond(double sps);

    bool isRunning() const;
    bool isFinished() const;
    QString title() const;   // e.g. "Decision Tree vs Random Forest"

signals:
    void runningChanged(bool running);
    void raceFinished(const QString &summary);
    void message(const QString &text);

private:
    struct Lane {
        QWidget *box = nullptr;
        QComboBox *combo = nullptr;    // Duel only
        ParamPanel *params = nullptr;  // Duel only
        QLabel *name = nullptr;        // Grid only
        QLabel *stats = nullptr;
        QLabel *time = nullptr;
        QLabel *badge = nullptr;
        PlotView *view = nullptr;
        bool finished = false;
    };
    Mode mode;
    Metric metric = Metric::TestError;
    Task task = Task::Regression;
    QVector<Lane> lanes;
    QGridLayout *layout = nullptr;

    QTimer *clock = nullptr;
    QElapsedTimer frameClock;
    double stepsPerSecond = 300.0;
    double carry = 0.0;       // fraction of a step left from the last frame
    double loadScale = 1.0;   // < 1 when the machine can't keep up: slows all lanes equally

    void onClockTick();
    void createLane(int index);
    int laneCount() const;    // lanes in use for the current task
    QString laneName(const Lane &lane) const;
    double metricValue(const Lane &lane) const;   // lower is better, infinite = no result
    QString metricText(const Lane &lane) const;
    void updateStatsText(int index);
    void onLaneFinished(int index);
    void announceResult();
    void clearResults();
    void setBadge(Lane &lane, const QString &text, const char *color);
};
