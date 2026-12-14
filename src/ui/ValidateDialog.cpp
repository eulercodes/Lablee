#include "ValidateDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <memory>

#include "JobDialog.h"
#include "formats/Formats.h"

#include "UiUtil.h"

namespace lablee {

ValidateDialog::ValidateDialog(Project& project, QWidget* parent) : QDialog(parent), proj_(project) {
    setWindowTitle(tr("Validate dataset"));
    fitToScreen(this, QSize(1100, 700));
    auto* root = new QVBoxLayout(this);

    auto* opts = new QHBoxLayout;
    auto* left = new QVBoxLayout;
    coords_ = new QCheckBox(tr("Coordinates outside the image"));
    degenerate_ = new QCheckBox(tr("Empty and degenerate shapes"));
    classes_ = new QCheckBox(tr("Invalid class ids"));
    duplicates_ = new QCheckBox(tr("Duplicate annotations"));
    pairs_ = new QCheckBox(tr("Missing and orphan image/label pairs"));
    files_ = new QCheckBox(tr("Corrupt, unreadable or externally edited files"));
    unlabeled_ = new QCheckBox(tr("List images without labels (as notes)"));
    for (QCheckBox* c : {coords_, degenerate_, classes_, duplicates_, pairs_, files_, unlabeled_}) { c->setChecked(true); left->addWidget(c); }
    opts->addLayout(left);
    auto* form = new QFormLayout;
    tol_ = new QDoubleSpinBox; tol_->setRange(0, 50); tol_->setValue(0.5); tol_->setSuffix(" px");
    minSize_ = new QDoubleSpinBox; minSize_->setRange(0, 100); minSize_->setValue(1.0); minSize_->setSuffix(" px");
    dupIou_ = new QDoubleSpinBox; dupIou_->setRange(0.5, 1.0); dupIou_->setSingleStep(0.01); dupIou_->setDecimals(2); dupIou_->setValue(0.95);
    form->addRow(tr("Coordinate tolerance"), tol_);
    form->addRow(tr("Minimum shape size"), minSize_);
    form->addRow(tr("Duplicate IoU from"), dupIou_);
    opts->addLayout(form);
    opts->addStretch();
    auto* buttons = new QVBoxLayout;
    auto* run = new QPushButton(tr("Validate project"));
    run->setDefault(true);
    auto* runDs = new QPushButton(tr("Validate exported dataset..."));
    auto* fix = new QPushButton(tr("Fix automatically..."));
    auto* save = new QPushButton(tr("Save report..."));
    for (QPushButton* b : {run, runDs, fix, save}) buttons->addWidget(b);
    opts->addLayout(buttons);
    root->addLayout(opts);

    auto* row = new QHBoxLayout;
    summary_ = new QLabel(tr("Choose the checks and run the validation."));
    filter_ = new QComboBox;
    filter_->addItems({tr("All"), tr("Errors"), tr("Warnings"), tr("Notes")});
    row->addWidget(summary_, 1);
    row->addWidget(new QLabel(tr("Show")));
    row->addWidget(filter_);
    root->addLayout(row);

    tree_ = new QTreeWidget;
    tree_->setColumnCount(5);
    tree_->setHeaderLabels({tr("Severity"), tr("Check"), tr("Image or file"), tr("Annotation"), tr("Message")});
    tree_->setRootIsDecorated(false);
    tree_->setUniformRowHeights(true);
    tree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree_->header()->setSectionResizeMode(2, QHeaderView::Interactive);
    tree_->header()->setStretchLastSection(true);
    tree_->setColumnWidth(2, 320);
    root->addWidget(tree_, 1);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Close);
    root->addWidget(bb);

    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(run, &QPushButton::clicked, this, [this] { runProject(); });
    connect(runDs, &QPushButton::clicked, this, [this] { runDataset(); });
    connect(fix, &QPushButton::clicked, this, [this] { runFix(); });
    connect(save, &QPushButton::clicked, this, [this] { saveReport(); });
    connect(filter_, &QComboBox::currentIndexChanged, this, [this] { showReport(); });
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it) {
        const QString img = it->data(2, Qt::UserRole).toString();
        if (!img.isEmpty()) emit jumpTo(img, it->data(3, Qt::UserRole).toInt());
    });
}

ValidateOptions ValidateDialog::options() const {
    ValidateOptions o;
    o.coordinates = coords_->isChecked(); o.degenerate = degenerate_->isChecked(); o.classes = classes_->isChecked();
    o.duplicates = duplicates_->isChecked(); o.pairs = pairs_->isChecked(); o.files = files_->isChecked();
    o.reportUnlabeled = unlabeled_->isChecked();
    o.tolerancePx = tol_->value(); o.minSizePx = minSize_->value(); o.duplicateIou = dupIou_->value();
    return o;
}

void ValidateDialog::runProject() {
    auto snap = std::make_shared<Project>(proj_);
    auto res = std::make_shared<ValidationReport>();
    const ValidateOptions o = options();
    const JobOutcome out = runJob(this, tr("Validating %1 images...").arg(proj_.images.size()), [snap, res, o](const JobRunner::Progress& progress, QString*) {
        *res = validateProject(*snap, o, progress);
        return !res->cancelled;
    });
    if (out != JobOutcome::Ok) { if (out == JobOutcome::Failed) QMessageBox::warning(this, tr("Validation failed"), tr("The validation stopped unexpectedly.")); return; }
    report_ = *res;
    showReport();
    QSet<QString> bad;
    for (const Issue& i : report_.issues) if (i.severity != Severity::Info && !i.image.isEmpty()) bad << i.image;
    QStringList list;
    for (const QString& p : proj_.images) if (bad.contains(p)) list << p;
    emit problemImages(list);
}

void ValidateDialog::runDataset() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Exported dataset folder (contains images/ and labels/)"), proj_.imageDir);
    if (dir.isEmpty()) return;
    QStringList names;
    for (const FormatInfo& f : allFormats()) if (f.id != "lablee") names << f.id + "  " + f.name;
    bool ok = false;
    const QString pick = QInputDialog::getItem(this, tr("Dataset format"), tr("Format of the label files:"), names, 0, false, &ok);
    if (!ok) return;
    const QString fmt = pick.section("  ", 0, 0);
    auto res = std::make_shared<ValidationReport>();
    const JobOutcome out = runJob(this, tr("Validating dataset..."), [dir, fmt, res](const JobRunner::Progress& progress, QString*) {
        *res = validateDataset(dir, fmt, progress);
        return !res->cancelled;
    });
    if (out != JobOutcome::Ok) return;
    report_ = *res;
    showReport();
}

void ValidateDialog::runFix() {
    QDialog d(this);
    d.setWindowTitle(tr("Fix automatically"));
    auto* lay = new QVBoxLayout(&d);
    lay->addWidget(new QLabel(tr("Fixes rewrite label files for the images that need them. Back up your labels first if unsure.")));
    auto* clamp = new QCheckBox(tr("Clamp boxes and polygons that stick out of the image"));
    auto* degen = new QCheckBox(tr("Remove empty and degenerate shapes"));
    auto* dup = new QCheckBox(tr("Remove duplicates of the same class (keep the first)"));
    for (QCheckBox* c : {clamp, degen, dup}) { c->setChecked(true); lay->addWidget(c); }
    lay->addWidget(new QLabel(tr("Not fixed automatically: invalid class ids, rotated shapes outside the image, self-intersecting polygons, class conflicts.")));
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted) return;

    FixOptions fo;
    fo.clamp = clamp->isChecked(); fo.removeDegenerate = degen->isChecked(); fo.removeDuplicates = dup->isChecked();
    const ValidateOptions vo = options();
    fo.tolerancePx = vo.tolerancePx; fo.minSizePx = vo.minSizePx; fo.duplicateIou = vo.duplicateIou;
    emit aboutToFix();
    auto snap = std::make_shared<Project>(proj_);
    auto res = std::make_shared<FixResult>();
    QString err;
    const JobOutcome out = runJob(this, tr("Fixing labels..."), [snap, res, fo](const JobRunner::Progress& progress, QString* e) {
        *res = fixProject(*snap, QStringList(), fo, progress);
        if (!res->error.isEmpty()) *e = res->error;
        return res->error.isEmpty();
    }, &err);
    emit labelsModified();
    if (out == JobOutcome::Failed) { QMessageBox::warning(this, tr("Fix failed"), err); return; }
    QMessageBox::information(this, tr("Fixes applied"), tr("%1 images rewritten: %2 clamped, %3 degenerate removed, %4 duplicates removed.")
                                                             .arg(res->images).arg(res->clamped).arg(res->removedDegenerate).arg(res->removedDuplicates));
    runProject();
}

void ValidateDialog::showReport() {
    tree_->clear();
    const int mode = filter_->currentIndex();  // 0 all, 1 errors, 2 warnings, 3 notes
    const Severity want[] = {Severity::Info, Severity::Error, Severity::Warning, Severity::Info};
    int shown = 0;
    const int limit = 20000;
    QList<QTreeWidgetItem*> items;
    for (const Issue& i : report_.issues) {
        if (mode > 0 && i.severity != want[mode]) continue;
        if (++shown > limit) break;
        auto* it = new QTreeWidgetItem({severityName(i.severity), i.code, QFileInfo(!i.file.isEmpty() ? i.file : i.image).fileName() + (i.line ? QString(":%1").arg(i.line) : QString()),
                                        i.index >= 0 ? QString::number(i.index + 1) : QString(), i.message});
        it->setToolTip(2, !i.file.isEmpty() ? i.file : i.image);
        it->setData(2, Qt::UserRole, i.image);
        it->setData(3, Qt::UserRole, i.index);
        items << it;
    }
    tree_->addTopLevelItems(items);
    QString s = tr("%1 errors, %2 warnings, %3 notes").arg(report_.count(Severity::Error)).arg(report_.count(Severity::Warning)).arg(report_.count(Severity::Info));
    if (!report_.summary.isEmpty()) s += "   |   " + report_.summary.join("   ");
    if (shown > limit) s += tr("   (first %1 shown, save the report for all)").arg(limit);
    summary_->setText(s);
}

void ValidateDialog::saveReport() {
    QString filter;
    const QString path = QFileDialog::getSaveFileName(this, tr("Save report"), "validation-report.json", tr("JSON (*.json);;CSV (*.csv);;Text (*.txt)"), &filter);
    if (path.isEmpty()) return;
    QByteArray bytes = path.endsWith(".csv") ? reportToCsv(report_) : path.endsWith(".txt") ? reportToText(report_).toUtf8() : reportToJson(report_);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()) QMessageBox::warning(this, tr("Cannot save"), f.errorString());
}

}  // namespace lablee
