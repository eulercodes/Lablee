#pragma once
#include <QWidget>

#include "core/JobRunner.h"

namespace lablee {

enum class JobOutcome { Ok, Failed, Cancelled };

// Runs `fn` on a worker thread while showing a cancellable progress dialog. The UI stays responsive (the dialog is
// window-modal, so the rest of the window cannot be edited meanwhile). `fn` must only touch its own copies of state.
JobOutcome runJob(QWidget* parent, const QString& title, JobRunner::Fn fn, QString* error = nullptr);

}  // namespace lablee
