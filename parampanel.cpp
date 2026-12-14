#include "parampanel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>

ParamPanel::ParamPanel(QWidget *parent)
    : QWidget(parent)
    , layout(new QHBoxLayout(this))
{
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(22);
    layout->addStretch(1);
}

void ParamPanel::showLearner(const Learner &learner, int limit)
{
    QVector<Learner::Param> params = learner.params();
    if (limit >= 0) params = params.mid(0, limit);

    // Same settings as before: only move the sliders, so a drag isn't interrupted
    bool same = params.size() == rows.size();
    for (int i = 0; same && i < rows.size(); ++i)
        same = params[i].key == rows[i].param.key && params[i].values == rows[i].param.values;

    if (!same) {
        for (const Row &row : rows) {
            row.box->hide();
            row.box->deleteLater();
        }
        rows.clear();
        for (const Learner::Param &p : params) {
            Row row;
            row.param = p;
            row.box = new QWidget(this);
            row.box->setToolTip(p.tip);
            row.box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
            auto *h = new QHBoxLayout(row.box);
            h->setContentsMargins(0, 0, 0, 0);
            h->setSpacing(8);
            h->addWidget(new QLabel(p.label, row.box));
            row.slider = new QSlider(Qt::Horizontal, row.box);
            row.slider->setRange(0, p.values.size() - 1);
            row.slider->setPageStep(1);
            row.slider->setFixedWidth(qBound(44, 12 * int(p.values.size()), 110));
            h->addWidget(row.slider);
            row.value = new QLabel(row.box);
            int widest = 0;
            for (int i = 0; i < p.values.size(); ++i)
                widest = qMax(widest, row.value->fontMetrics().horizontalAdvance(p.text(i)));
            row.value->setFixedWidth(widest + 4);
            h->addWidget(row.value);
            connect(row.slider, &QSlider::valueChanged, this, [this, key = p.key](int index) {
                refresh();
                emit changed(key, index);
            });
            layout->insertWidget(rows.size(), row.box);
            rows << row;
            row.box->show();
        }
    }
    for (Row &row : rows) {
        const QSignalBlocker block(row.slider);
        row.slider->setValue(learner.paramIndex(row.param.key));
    }
    refresh();
}

void ParamPanel::setIndex(const QString &key, int index)
{
    for (Row &row : rows)
        if (row.param.key == key) row.slider->setValue(index);
}

void ParamPanel::refresh()
{
    for (Row &row : rows) {
        row.value->setText(row.param.text(row.slider->value()));
        for (const Row &other : rows)
            if (other.param.key == row.param.needs) row.box->setEnabled(other.slider->value() != 0);
    }
}
