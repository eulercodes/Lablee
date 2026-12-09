#pragma once
#include <QObject>
#include <QString>
#include <atomic>
#include <functional>
#include <memory>

class QThread;

namespace lablee {

// Runs one long operation (dataset export, validation, augmentation...) on a worker thread.
// The job receives a progress callback that returns false once cancel() was requested.
// Jobs must work on their own copy of any shared state (Project is cheap to copy).
class JobRunner : public QObject {
    Q_OBJECT
public:
    using Progress = std::function<bool(int, int)>;
    using Fn = std::function<bool(const Progress&, QString* error)>;
    explicit JobRunner(QObject* parent = nullptr);
    ~JobRunner() override;
    void start(Fn fn);
    void cancel() { cancelled_ = true; }
    bool isRunning() const { return running_; }

signals:
    void progress(int done, int total);
    void finished(bool ok, const QString& error, bool cancelled);

private:
    std::atomic<bool> cancelled_{false};
    std::atomic<bool> running_{false};
    QThread* thread_ = nullptr;
};

}  // namespace lablee
