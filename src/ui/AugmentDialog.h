#pragma once
#include <QDialog>
#include <QImage>

#include "aug/Augment.h"
#include "core/Project.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTableWidget;

namespace lablee {

// Choose, tune and preview augmentations, then write an augmented dataset.
class AugmentDialog : public QDialog {
    Q_OBJECT
public:
    AugmentDialog(Project& project, const QString& currentImage, QWidget* parent = nullptr);

private:
    QVector<AugStep> pipeline() const;
    void setPipeline(const QVector<AugStep>& p);
    void preview();
    void generate();
    bool loadSample(const QString& path, Sample& s) const;

    Project& proj_;
    QString image_;
    QTableWidget* table_;
    QLabel* view_;
    QLineEdit* out_;
    QComboBox *format_, *preset_;
    QSpinBox *copies_, *seed_;
    QCheckBox* keep_;
    unsigned previewCounter_ = 0;
};

}  // namespace lablee
