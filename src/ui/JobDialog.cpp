#include "JobDialog.h"

#include <QEventLoop>
#include <QProgressDialog>

namespace lablee {

JobOutcome runJob(QWidget* parent, const QString& title, JobRunner::Fn fn, QString* error) {
    QProgressDialog dlg(title, QObject::tr("Cancel"), 0, 0, parent);
    dlg.setWindowModality(Qt::WindowModal);
    dlg.setMinimumDuration(0);
    dlg.setAutoClose(false);
    dlg.setAutoReset(false);
    dlg.setWindowTitle(QObject::tr("Working"));
    JobRunner runner;
    QEventLoop loop;
    JobOutcome outcome = JobOutcome::Failed;
    QString err;
    QObject::connect(&runner, &JobRunner::progress, &dlg, [&dlg](int done, int total) {
        dlg.setMaximum(std::max(1, total));
        dlg.setValue(done);
    });
    QObject::connect(&dlg, &QProgressDialog::canceled, &runner, &JobRunner::cancel);
    QObject::connect(&runner, &JobRunner::finished, &loop, [&](bool ok, const QString& e, bool cancelled) {
        outcome = cancelled ? JobOutcome::Cancelled : (ok ? JobOutcome::Ok : JobOutcome::Failed);
        err = e;
        loop.quit();
    });
    dlg.show();
    runner.start(std::move(fn));
    loop.exec();
    dlg.close();
    if (error) *error = err;
    return outcome;
}

}  // namespace lablee
