#include "JobRunner.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QThread>

namespace lablee {

JobRunner::JobRunner(QObject* parent) : QObject(parent) {}

JobRunner::~JobRunner() {
    cancelled_ = true;
    if (thread_) { thread_->wait(); delete thread_; }
}

void JobRunner::start(Fn fn) {
    if (running_) return;
    if (thread_) { thread_->wait(); delete thread_; thread_ = nullptr; }
    cancelled_ = false;
    running_ = true;
    QPointer<JobRunner> self(this);
    thread_ = QThread::create([self, fn]() {
        if (!self) return;
        QElapsedTimer clock;
        clock.start();
        auto progress = [&](int done, int total) {
            if (self && (clock.elapsed() > 60 || done >= total)) {  // throttle UI updates
                clock.restart();
                QMetaObject::invokeMethod(self.data(), [self, done, total] { if (self) emit self->progress(done, total); }, Qt::QueuedConnection);
            }
            return !self->cancelled_.load();
        };
        QString err;
        bool ok = false;
        try {
            ok = fn(progress, &err);
        } catch (const std::exception& e) {
            err = QString("Unexpected error: ") + e.what();
        }
        const bool wasCancelled = self && self->cancelled_.load();
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, ok, err, wasCancelled] {
            if (!self) return;
            self->running_ = false;
            emit self->finished(ok, err, wasCancelled);
        }, Qt::QueuedConnection);
    });
    thread_->start();
}

}  // namespace lablee
