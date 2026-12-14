#pragma once
#include <QDialog>

#include "core/Validator.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QTreeWidget;

namespace lablee {

// Dataset quality control: run the checks in the background, browse the findings, jump to the offending
// annotation, apply the safe automatic fixes, and save the report.
class ValidateDialog : public QDialog {
    Q_OBJECT
public:
    ValidateDialog(Project& project, QWidget* parent = nullptr);

signals:
    void jumpTo(const QString& imagePath, int annotationIndex);  // annotationIndex is 0-based, -1 for none
    void problemImages(const QStringList& imagePaths);           // images with errors or warnings after a project validation
    void aboutToFix();                                           // save pending edits before label files are rewritten
    void labelsModified();                                       // the fixes rewrote label files

private:
    ValidateOptions options() const;
    void runProject();
    void runDataset();
    void runFix();
    void showReport();
    void saveReport();

    Project& proj_;
    ValidationReport report_;
    QCheckBox *coords_, *degenerate_, *classes_, *duplicates_, *pairs_, *files_, *unlabeled_;
    QDoubleSpinBox *tol_, *minSize_, *dupIou_;
    QComboBox* filter_;
    QTreeWidget* tree_;
    QLabel* summary_;
};

}  // namespace lablee
