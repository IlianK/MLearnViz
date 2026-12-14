#pragma once
#include "metrics.h"

#include <QHash>
#include <QMainWindow>

class ChartView;
class CodeDrawer;
class ParamPanel;
class PlotView;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QSlider;
class QStackedWidget;
class RaceView;
class SweepRunner;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    PlotView *plot = nullptr;
    CodeDrawer *codeDrawer = nullptr;
    ParamPanel *params = nullptr;
    ChartView *progressChart = nullptr;   // error after every round
    ChartView *sweepChart = nullptr;      // error for every complexity setting
    SweepRunner *sweeps = nullptr;
    QString sweepOf;                      // the algorithm the sweep on screen belongs to

    QComboBox *countCombo = nullptr;
    QComboBox *datasetCombo = nullptr;
    QComboBox *brushCombo = nullptr;
    QComboBox *metricCombo = nullptr;
    QPushButton *playButton = nullptr;
    QPushButton *pauseButton = nullptr;
    QPushButton *clearButton = nullptr;
    QSlider *speedSlider = nullptr;
    QLabel *timeLabel = nullptr;
    QLabel *roundLabel = nullptr;
    QLabel *modelLabel = nullptr;
    QLabel *trainLabel = nullptr;
    QLabel *testLabel = nullptr;
    QWidget *singleStats = nullptr;   // one algorithm only
    QWidget *winnerBy = nullptr;      // races only
    QWidget *legend = nullptr;
    QHBoxLayout *legendRow = nullptr;

    QStackedWidget *pages = nullptr;
    RaceView *raceView = nullptr;      // two lanes
    RaceView *compareView = nullptr;   // every algorithm of the task
    RaceView *activeRace = nullptr;    // the one on screen, nullptr for a single algorithm
    QPushButton *raceButton = nullptr;
    QPushButton *compareButton = nullptr;

    QHash<QPushButton *, QString> learnerButtons;   // button -> algorithm key
    QPushButton *selectedButton = nullptr;

    QWidget *createSidebar();
    QWidget *createPage();
    QWidget *createToolbar();
    QWidget *createStatsRow();
    void selectLearner(QPushButton *button);
    void taskChanged();   // other datasets, brushes, legend and metrics
    void setRaceMode(RaceView *race);
    void syncRace();      // the race gets the points currently on screen
    void updateLearner();
    void updateProgress();
    void requestSweep();
    void showSweep(const Sweep &sweep);
    void onSpeedChanged(int value);
    QString learnerName() const;
};
