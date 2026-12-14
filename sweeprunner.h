#pragma once
#include "metrics.h"

#include <QObject>

class QThread;

// Tries every complexity setting in the background. While one sweep is running,
// only the newest request waits; results of older ones are dropped.
class SweepRunner : public QObject
{
    Q_OBJECT
public:
    explicit SweepRunner(QObject *parent = nullptr);
    ~SweepRunner() override;

    void request(const QString &key, const Settings &settings, const Dataset &data);

signals:
    void ready(const Sweep &sweep);

private:
    struct Job {
        QString key;
        Settings settings;
        Dataset data;
    };
    Job next;
    bool waiting = false;
    QThread *thread = nullptr;

    void startNext();
};
