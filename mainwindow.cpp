#include "mainwindow.h"
#include "chartview.h"
#include "codedrawer.h"
#include "learners/learnerregistry.h"
#include "parampanel.h"
#include "plotview.h"
#include "raceview.h"
#include "sweeprunner.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QtMath>

namespace {
const char *kSelectedStyle = "background-color: #4e6ef2; color: white; font-weight: bold;";

QPushButton *toolButton(const QString &text, const QString &icon, QWidget *parent)
{
    auto *b = new QPushButton(QIcon(":/icons/icons/" + icon), text, parent);
    b->setIconSize(QSize(25, 25));
    b->setMinimumSize(90, 36);
    b->setMaximumHeight(36);
    return b;
}

QLabel *groupLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    QFont f = l->font();
    f.setBold(true);
    l->setFont(f);
    l->setAlignment(Qt::AlignCenter);
    return l;
}

enum class Shape { Dot, Ring, Line, Cross, Plus };

QPixmap symbol(Shape shape, const QColor &c)
{
    QPixmap pm(14, 14);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    switch (shape) {
    case Shape::Dot:
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QPointF(7, 7), 5, 5);
        break;
    case Shape::Ring:
        p.setPen(QPen(c, 2));
        p.drawEllipse(QPointF(7, 7), 4.5, 4.5);
        break;
    case Shape::Line:
        p.setPen(QPen(c, 3, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(2, 7, 12, 7);
        break;
    case Shape::Cross:
        p.setPen(QPen(c, 1.8));
        p.drawLine(QPointF(3, 3), QPointF(11, 11));
        p.drawLine(QPointF(3, 11), QPointF(11, 3));
        break;
    case Shape::Plus:
        p.setPen(QPen(c, 3, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(2, 7, 12, 7);
        p.drawLine(7, 2, 7, 12);
        break;
    }
    return pm;
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("LearnViz");
    QLocale::setDefault(QLocale(QLocale::English));   // the whole interface is English

    auto *central = new QWidget(this);
    auto *columns = new QHBoxLayout(central);
    columns->setContentsMargins(9, 9, 9, 0);
    columns->setSpacing(12);

    // One algorithm, Race and Compare all share the space under the toolbar
    pages = new QStackedWidget(central);
    pages->addWidget(createPage());
    raceView = new RaceView(RaceView::Mode::Duel, pages);
    compareView = new RaceView(RaceView::Mode::Grid, pages);
    pages->addWidget(raceView);
    pages->addWidget(compareView);

    legend = new QWidget(central);
    legendRow = new QHBoxLayout(legend);
    legendRow->setContentsMargins(0, 2, 0, 4);
    legendRow->setSpacing(5);

    auto *right = new QVBoxLayout;
    right->setSpacing(6);
    right->addWidget(createToolbar());
    right->addWidget(createStatsRow());
    right->addWidget(pages, 1);
    right->addWidget(legend);
    columns->addWidget(createSidebar());
    columns->addLayout(right, 1);
    setCentralWidget(central);

    sweeps = new SweepRunner(this);
    connect(sweeps, &SweepRunner::ready, this, &MainWindow::showSweep);

    connect(codeDrawer, &CodeDrawer::coveredWidthChanged, plot, &PlotView::setRightInset);
    connect(plot, &PlotView::learnerChanged, this, &MainWindow::updateLearner);
    connect(plot, &PlotView::dataChanged, this, &MainWindow::requestSweep);
    connect(plot, &PlotView::progressed, this, &MainWindow::updateProgress);
    connect(plot, &PlotView::codeLineChanged, codeDrawer, &CodeDrawer::setCurrentLine);
    connect(plot, &PlotView::trainingTimeChanged, this, [this](const QString &text) {
        timeLabel->setText("Training time: " + text);
    });
    connect(plot, &PlotView::runningChanged, this, [this](bool running) {
        playButton->setEnabled(!running);
        pauseButton->setEnabled(running);
    });
    connect(plot, &PlotView::finished, this, [this](const QString &s) { statusBar()->showMessage(s); });
    connect(plot, &PlotView::message, this, [this](const QString &s) { statusBar()->showMessage(s, 5000); });
    connect(params, &ParamPanel::changed, plot, &PlotView::changeSetting);
    connect(sweepChart, &ChartView::placeClicked, this, [this](int place) {
        params->setIndex(plot->learner().params().first().key, place);
    });
    for (RaceView *race : {raceView, compareView}) {
        connect(race, &RaceView::runningChanged, this, [this, race](bool running) {
            if (race != activeRace) return;
            playButton->setEnabled(!running);
            pauseButton->setEnabled(running);
        });
        connect(race, &RaceView::raceFinished, this, [this, race](const QString &s) {
            if (race == activeRace) statusBar()->showMessage(s);
        });
        connect(race, &RaceView::message, this, [this](const QString &s) { statusBar()->showMessage(s, 5000); });
    }

    pauseButton->setEnabled(false);
    plot->setRightInset(codeDrawer->coveredWidth());
    timeLabel->setText(QString::fromUtf8("Training time: …"));
    taskChanged();
    updateLearner();
    updateProgress();
    requestSweep();
    onSpeedChanged(speedSlider->value());

    statusBar()->showMessage("Pick an algorithm and press Play. Click to add points, drag to move them, "
                             "right-click to remove them");
    resize(1360, 860);
}

QWidget *MainWindow::createPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(8);

    params = new ParamPanel(page);
    v->addWidget(params);

    // The plot sits in a host that the pseudocode drawer slides over
    auto *host = new QWidget(page);
    auto *hostLayout = new QVBoxLayout(host);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    plot = new PlotView(host);
    hostLayout->addWidget(plot);
    codeDrawer = new CodeDrawer(host);
    v->addWidget(host, 1);

    auto *charts = new QHBoxLayout;
    charts->setSpacing(10);
    progressChart = new ChartView(page);
    progressChart->setCut(12.0);   // the first rounds are far off
    progressChart->setHint("Press Play to see the error fall");
    sweepChart = new ChartView(page);
    sweepChart->setToolTip("The finished model for every setting. Click to choose one.");
    charts->addWidget(progressChart, 1);
    charts->addWidget(sweepChart, 1);
    v->addLayout(charts);
    return page;
}

// --- Sidebar: what to run ---------------------------------------------------

QWidget *MainWindow::createSidebar()
{
    auto *content = new QWidget;
    auto *v = new QVBoxLayout(content);
    v->setContentsMargins(0, 0, 4, 0);
    v->setSpacing(5);

    auto *title = new QLabel("LearnViz", content);
    QFont f = title->font();
    f.setPointSize(15);
    f.setBold(true);
    title->setFont(f);
    title->setAlignment(Qt::AlignCenter);
    v->addWidget(title);

    auto addGroup = [&](const QString &name, const QString &tip, Task task) {
        QLabel *label = groupLabel(name, content);
        label->setToolTip(tip);
        v->addWidget(label);
        for (const QString &key : LearnerRegistry::keys(task)) {
            auto *b = new QPushButton(LearnerRegistry::displayName(key), content);
            learnerButtons.insert(b, key);
            connect(b, &QPushButton::clicked, this, [this, b] { selectLearner(b); });
            v->addWidget(b);
            if (key == plot->learnerKey()) {
                b->setStyleSheet(kSelectedStyle);
                selectedButton = b;
            }
        }
    };
    addGroup("Regression", "Predict a number: how high is the curve at x?", Task::Regression);
    addGroup("Classification", "Predict a class: is a point here blue or orange?", Task::Classification);
    addGroup("Clustering", "Find groups without being told any classes", Task::Clustering);

    v->addWidget(groupLabel("Compare", content));
    raceButton = new QPushButton("Race", content);
    raceButton->setToolTip("Two algorithms, or one with two settings, side by side on the same points");
    compareButton = new QPushButton("Compare all", content);
    compareButton->setToolTip("Every algorithm for this task on the same points, ranked at the end");
    for (QPushButton *b : {raceButton, compareButton}) {
        b->setCheckable(true);
        b->setStyleSheet(QString("QPushButton:checked { %1 }").arg(kSelectedStyle));
        v->addWidget(b);
    }
    connect(raceButton, &QPushButton::toggled, this, [this](bool on) { setRaceMode(on ? raceView : nullptr); });
    connect(compareButton, &QPushButton::toggled, this, [this](bool on) { setRaceMode(on ? compareView : nullptr); });

    v->addSpacing(6);
    v->addWidget(groupLabel("Points", content));
    auto *grid = new QGridLayout;
    grid->setVerticalSpacing(5);
    brushCombo = new QComboBox(content);
    brushCombo->setToolTip("What a click on the plane adds. The right mouse button always removes points.");
    connect(brushCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        plot->setBrush(PlotView::Brush(brushCombo->currentData().toInt()));
    });
    grid->addWidget(new QLabel("Click", content), 0, 0);
    grid->addWidget(brushCombo, 0, 1);

    auto *noise = new QComboBox(content);
    noise->addItem("Low", 0.1);
    noise->addItem("Medium", 0.4);
    noise->addItem("High", 0.8);
    noise->setCurrentIndex(1);
    noise->setToolTip("How messy generated points are. Changing it generates new ones.");
    connect(noise, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, noise] {
        plot->setNoise(noise->currentData().toDouble());
        syncRace();
    });
    grid->addWidget(new QLabel("Noise", content), 1, 0);
    grid->addWidget(noise, 1, 1);
    grid->setColumnStretch(1, 1);
    v->addLayout(grid);
    v->addStretch();

    auto *scroll = new QScrollArea(this);
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFixedWidth(196);
    return scroll;
}

// --- Toolbar and stats ------------------------------------------------------

QWidget *MainWindow::createToolbar()
{
    auto *row = new QWidget(this);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(6);

    countCombo = new QComboBox(row);
    for (int n : {40, 100, 250}) countCombo->addItem(QString("%1 points").arg(n), n);
    countCombo->setCurrentIndex(1);
    countCombo->setMinimumHeight(36);
    countCombo->setToolTip("How many points to generate. 30% of them are only used for testing.");
    connect(countCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        plot->setCount(countCombo->currentData().toInt());
        syncRace();
    });

    datasetCombo = new QComboBox(row);
    datasetCombo->setMinimumHeight(36);
    datasetCombo->setMinimumWidth(140);
    datasetCombo->setToolTip("What to learn. Picking one generates it right away.");
    auto generate = [this] {
        plot->generate(datasetCombo->currentData().toString());
        syncRace();
        statusBar()->showMessage("New points. Press Play to learn from them", 5000);
    };
    connect(datasetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, generate);

    auto *generateButton = toolButton("Generate", "shuffle-svgrepo-com.svg", row);
    generateButton->setToolTip("Generate new points of the chosen kind");
    connect(generateButton, &QPushButton::clicked, this, generate);

    auto *restart = toolButton("Restart", "restart-svgrepo-com.svg", row);
    restart->setToolTip("Forget what was learned and keep the points");
    playButton = toolButton("Play", "play-svgrepo-com.svg", row);
    pauseButton = toolButton("Pause", "pause-svgrepo-com.svg", row);
    auto *step = toolButton("Step", "rewind-forward-svgrepo-com.svg", row);
    step->setToolTip("Perform exactly one step");
    clearButton = toolButton("Clear", "eraser.svg", row);
    clearButton->setToolTip("Remove all points");

    connect(restart, &QPushButton::clicked, this, [this] {
        if (activeRace)
            activeRace->restart();
        else
            plot->restart();
        statusBar()->clearMessage();
    });
    connect(playButton, &QPushButton::clicked, this, [this] {
        if (activeRace) {
            activeRace->play();
            if (activeRace->isRunning())
                statusBar()->showMessage(QString::fromUtf8("Race: %1…").arg(activeRace->title()));
            return;
        }
        plot->play();
        if (plot->isRunning())
            statusBar()->showMessage(QString::fromUtf8("%1 is learning…").arg(learnerName()));
    });
    connect(pauseButton, &QPushButton::clicked, this, [this] {
        if (activeRace)
            activeRace->pause();
        else
            plot->pause();
        statusBar()->showMessage("Paused");
    });
    connect(step, &QPushButton::clicked, this, [this] {
        if (activeRace) {
            activeRace->stepOnce();
            if (!activeRace->isFinished())
                statusBar()->showMessage("Race: one step for every lane (press Play to continue)");
            return;
        }
        plot->stepOnce();
        if (!plot->isFinished())
            statusBar()->showMessage(QString("%1: single step (press Play to continue)").arg(learnerName()));
    });
    connect(clearButton, &QPushButton::clicked, this, [this] {
        plot->clearPoints();
        statusBar()->showMessage("Click on the plane to add points", 5000);
    });

    h->addWidget(countCombo);
    h->addWidget(datasetCombo);
    for (QPushButton *b : {generateButton, restart, playButton, pauseButton, step, clearButton}) h->addWidget(b);
    h->addStretch();
    return row;
}

QWidget *MainWindow::createStatsRow()
{
    auto *row = new QWidget(this);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(10);

    h->addWidget(new QLabel("Speed", row));
    speedSlider = new QSlider(Qt::Horizontal, row);
    speedSlider->setRange(0, 100);
    speedSlider->setValue(50);
    speedSlider->setFixedWidth(150);
    connect(speedSlider, &QSlider::valueChanged, this, &MainWindow::onSpeedChanged);
    h->addWidget(speedSlider);
    h->addSpacing(20);

    singleStats = new QWidget(row);
    auto *stats = new QHBoxLayout(singleStats);
    stats->setContentsMargins(0, 0, 0, 0);
    stats->setSpacing(24);
    timeLabel = new QLabel(singleStats);
    timeLabel->setToolTip("Real time the algorithm needs to learn these points, measured without\n"
                          "animation (median of several runs). The Speed slider doesn't affect it.");
    roundLabel = new QLabel(singleStats);
    modelLabel = new QLabel(singleStats);
    trainLabel = new QLabel(singleStats);
    testLabel = new QLabel(singleStats);
    for (QLabel *l : {timeLabel, roundLabel, modelLabel, trainLabel, testLabel}) stats->addWidget(l);
    h->addWidget(singleStats);

    // Races: what decides the ranking, shared by Race and Compare all
    winnerBy = new QWidget(row);
    auto *pick = new QHBoxLayout(winnerBy);
    pick->setContentsMargins(0, 0, 0, 0);
    pick->addWidget(new QLabel("Winner by", winnerBy));
    metricCombo = new QComboBox(winnerBy);
    metricCombo->setToolTip("What decides the ranking; changing it re-ranks a finished race");
    connect(metricCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        const auto m = RaceView::Metric(metricCombo->currentData().toInt());
        raceView->setMetric(m);
        compareView->setMetric(m);
    });
    pick->addWidget(metricCombo);
    winnerBy->hide();
    h->addWidget(winnerBy);
    h->addStretch();
    return row;
}

// --- Switching --------------------------------------------------------------

void MainWindow::selectLearner(QPushButton *button)
{
    if (selectedButton) selectedButton->setStyleSheet("");
    button->setStyleSheet(kSelectedStyle);
    selectedButton = button;
    const Task before = plot->task();
    plot->chooseLearner(learnerButtons.value(button));
    if (plot->task() != before) taskChanged();
    statusBar()->clearMessage();
}

void MainWindow::taskChanged()
{
    const Task task = plot->task();
    {
        const QSignalBlocker b1(datasetCombo), b2(metricCombo);
        datasetCombo->clear();
        for (const QString &key : Datasets::keys(task)) datasetCombo->addItem(Datasets::displayName(key), key);
        datasetCombo->setCurrentIndex(datasetCombo->findData(plot->datasetKey()));
        metricCombo->clear();
        for (RaceView::Metric m : RaceView::metrics(task)) metricCombo->addItem(RaceView::metricName(m), int(m));
    }
    const auto metric = RaceView::Metric(metricCombo->currentData().toInt());
    raceView->setMetric(metric);
    compareView->setMetric(metric);

    brushCombo->clear();
    if (task == Task::Classification) {
        brushCombo->addItem("Adds blue", int(PlotView::Brush::Blue));
        brushCombo->addItem("Adds orange", int(PlotView::Brush::Orange));
    } else {
        brushCombo->addItem("Adds points", int(PlotView::Brush::Blue));
    }
    brushCombo->addItem("Erases", int(PlotView::Brush::Eraser));

    while (QLayoutItem *item = legendRow->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    auto add = [this](Shape shape, const QColor &c, const QString &text) {
        auto *icon = new QLabel(legend);
        icon->setPixmap(symbol(shape, c));
        legendRow->addWidget(icon);
        legendRow->addWidget(new QLabel(text, legend));
        legendRow->addSpacing(12);
    };
    if (task == Task::Regression) {
        add(Shape::Dot, Palette::kBlue, "Training point");
        add(Shape::Ring, Palette::kBlue, "Test point");
        add(Shape::Line, Palette::kModel, "Model");
        add(Shape::Line, Palette::kCurrent, "Split being tried");
    } else if (task == Task::Classification) {
        add(Shape::Dot, Palette::kBlue, "Blue, training");
        add(Shape::Ring, Palette::kBlue, "Blue, test");
        add(Shape::Dot, Palette::kOrange, "Orange, training");
        add(Shape::Ring, Palette::kOrange, "Orange, test");
        add(Shape::Line, QColor(240, 242, 248), "Border between the classes");
        add(Shape::Line, Palette::kCurrent, "Split being tried");
    } else {
        add(Shape::Dot, QColor(205, 210, 222), "Not assigned yet");
        add(Shape::Dot, Palette::cluster(0), "In a cluster");
        add(Shape::Cross, Palette::kNoise, "Noise");
        add(Shape::Plus, Palette::cluster(0), "Centre");
        add(Shape::Ring, Palette::kCurrent, "Current point");
    }
    legendRow->addStretch();
}

void MainWindow::setRaceMode(RaceView *race)
{
    plot->pause();
    raceView->pause();
    compareView->pause();
    activeRace = race;
    const bool on = race != nullptr;

    // Only one of Race / Compare all can be active
    const QSignalBlocker b1(raceButton), b2(compareButton);
    raceButton->setChecked(race == raceView);
    compareButton->setChecked(race == compareView);

    syncRace();
    pages->setCurrentIndex(race == raceView ? 1 : race == compareView ? 2 : 0);

    // Lanes are read-only and pick their own algorithms
    for (QPushButton *b : learnerButtons.keys()) b->setEnabled(!on);
    brushCombo->setEnabled(!on);
    clearButton->setEnabled(!on);
    (on ? singleStats : winnerBy)->hide();   // never both, or the window grows
    (on ? winnerBy : singleStats)->show();

    playButton->setEnabled(true);
    pauseButton->setEnabled(false);
    if (race == raceView)
        statusBar()->showMessage("Race: pick an algorithm and a setting per lane and press Play");
    else if (race == compareView)
        statusBar()->showMessage("Compare all: press Play to let every algorithm learn the same points");
    else
        statusBar()->clearMessage();
}

void MainWindow::syncRace()
{
    if (activeRace) activeRace->setShared(plot->dataset(), plot->settings());
}

// --- Live updates -----------------------------------------------------------

void MainWindow::updateLearner()
{
    const Learner &learner = plot->learner();
    codeDrawer->setCode(learnerName(), learner.pseudocode());
    params->showLearner(learner);
    const Learner::Param main = learner.params().first();
    sweepChart->setMarker(learner.paramIndex(main.key));
    QStringList places;
    for (int i = 0; i < main.values.size(); ++i) places << main.text(i);
    sweepChart->setPlaces(places);
    const bool clustering = plot->task() == Task::Clustering;
    sweepChart->setTitle((clustering ? "Silhouette by " : "Error by ") + main.label.toLower());
    sweepChart->setHint(clustering ? "Needs at least two clusters" : "No results with these points and settings");
    if (sweepOf != plot->learnerKey()) sweepChart->setLines({});
}

void MainWindow::updateProgress()
{
    const Learner &learner = plot->learner();
    const Scores &s = plot->scores();
    const Task task = plot->task();
    const bool clustering = task == Task::Clustering;
    roundLabel->setText(learner.roundName() + ": " + QLocale().toString(learner.round()));
    modelLabel->setText("Model: " + learner.modelText());
    modelLabel->setVisible(learner.roundName() != "Tree");   // would repeat the round
    if (clustering) {
        trainLabel->setText("Silhouette: " + Metrics::formatPlain(s.silhouette));
        trainLabel->setToolTip("From -1 to 1. High when clusters are tight and far from each other.\n"
                               "Points marked as noise count as 0.");
    } else {
        const QString what = task == Task::Regression ? "Average squared distance to the model (MSE)"
                                                      : "Share of points on the wrong side of the border";
        trainLabel->setText("Training error: " + Metrics::formatError(task, s.trainError));
        trainLabel->setToolTip(what + ", on the points the model learned from");
        testLabel->setText("Test error: " + Metrics::formatError(task, s.testError));
        testLabel->setToolTip(what + ",\non points the model has never seen");
    }
    testLabel->setVisible(!clustering);

    QVector<QPointF> train, test, spread;
    for (const PlotView::HistoryPoint &h : plot->history()) {
        train << QPointF(h.round, h.scores.trainError);
        test << QPointF(h.round, h.scores.testError);
        if (h.round > 0) spread << QPointF(h.round, h.scores.spread);
    }
    const QString round = learner.roundName().toLower();
    if (clustering) {
        progressChart->setTitle("Squared distance to the centre per round");
        progressChart->setLines({{"all points", Palette::kTrain, spread}});
    } else {
        progressChart->setTitle("Error per " + round);
        progressChart->setLines({{"training", Palette::kTrain, train}, {"test", Palette::kTest, test}});
    }
    progressChart->setLogarithmic(learner.roundName() == "Epoch");
    progressChart->setVisible(plot->learnerKey() != "DBSCAN");
}

void MainWindow::requestSweep()
{
    sweeps->request(plot->learnerKey(), plot->settingsOf(plot->learnerKey()), plot->dataset());
}

void MainWindow::showSweep(const Sweep &sweep)
{
    if (sweep.param != plot->learner().params().first().label) return;
    sweepOf = plot->learnerKey();
    QVector<QPointF> train, test, silhouette;
    auto sane = [](double error) { return error < 1e6 ? error : Scores::kNone; };   // not out of control
    for (int i = 0; i < sweep.scores.size(); ++i) {
        train << QPointF(i, sane(sweep.scores[i].trainError));
        test << QPointF(i, sane(sweep.scores[i].testError));
        silhouette << QPointF(i, sweep.scores[i].silhouette);
    }
    if (plot->task() == Task::Clustering)
        sweepChart->setLines({{"higher is better", Palette::kTrain, silhouette}});
    else
        sweepChart->setLines({{"training", Palette::kTrain, train}, {"test", Palette::kTest, test}});
}

// 5 to 20,000 steps per second, exponential so both ends are usable
void MainWindow::onSpeedChanged(int value)
{
    const double sps = 5.0 * qPow(4000.0, value / 100.0);
    plot->setStepsPerSecond(sps);
    raceView->setStepsPerSecond(sps);
    compareView->setStepsPerSecond(sps);
    speedSlider->setToolTip(QString("Animation speed: %1 steps/s").arg(QLocale().toString(qRound64(sps))));
}

QString MainWindow::learnerName() const
{
    return LearnerRegistry::displayName(plot->learnerKey());
}
