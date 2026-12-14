#pragma once
#include "learners/learner.h"

#include <QWidget>

class QHBoxLayout;
class QLabel;
class QSlider;

// One labelled slider per setting of the chosen algorithm, next to each other
class ParamPanel : public QWidget
{
    Q_OBJECT
public:
    explicit ParamPanel(QWidget *parent = nullptr);

    void showLearner(const Learner &learner, int limit = -1);   // limit: only the first settings
    void setIndex(const QString &key, int index);         // also reports the change

signals:
    void changed(const QString &key, int index);

private:
    struct Row {
        Learner::Param param;
        QWidget *box = nullptr;
        QLabel *value = nullptr;
        QSlider *slider = nullptr;
    };
    QVector<Row> rows;
    QHBoxLayout *layout = nullptr;

    void refresh();
};
