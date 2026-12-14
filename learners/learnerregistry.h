#pragma once
#include "learner.h"

#include <memory>

// All algorithms, by key
namespace LearnerRegistry {

QStringList keys(Task task);
QString displayName(const QString &key);
Task task(const QString &key);
std::unique_ptr<Learner> create(const QString &key);

}
