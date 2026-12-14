#include "sweeprunner.h"

#include <QThread>
#include <memory>

SweepRunner::SweepRunner(QObject *parent)
    : QObject(parent)
{
}

SweepRunner::~SweepRunner()
{
    if (!thread) return;
    thread->disconnect(this);
    thread->wait();
    delete thread;
}

void SweepRunner::request(const QString &key, const Settings &settings, const Dataset &data)
{
    next = {key, settings, data};
    waiting = true;
    if (!thread) startNext();
}

void SweepRunner::startNext()
{
    waiting = false;
    auto result = std::make_shared<Sweep>();
    thread = QThread::create([job = next, result] { *result = Fitting::sweep(job.key, job.settings, job.data); });
    connect(thread, &QThread::finished, this, [this, result] {
        thread->deleteLater();
        thread = nullptr;
        if (waiting)
            startNext();
        else
            emit ready(*result);
    });
    thread->start(QThread::LowPriority);
}
