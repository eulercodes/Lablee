#pragma once
#include <QDialog>

#include "ai/ModelRunner.h"

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QSpinBox;
class QStackedWidget;

namespace lablee {

// Create, edit and test teacher model profiles (local venv + command, or remote URL + auth).
class ModelsDialog : public QDialog {
    Q_OBJECT
public:
    ModelsDialog(const QString& testImage, const LabelSet& labels, QWidget* parent = nullptr);

private:
    void load(int row);
    void store();
    void refreshList();
    void updateWarning();
    void runSetup();
    void runTest();
    void fillTemplate(int which);
    void log(const QString& s);

    QString testImage_;
    LabelSet labels_;
    QList<ModelProfile> profiles_;
    int cur_ = -1;
    bool loading_ = false;

    QListWidget* list_;
    QLineEdit *name_, *venv_, *workDir_, *command_, *url_, *fileField_;
    QComboBox *kind_, *outFormat_, *method_, *bodyMode_;
    QPlainTextEdit *setup_, *env_, *headers_, *extra_, *log_;
    QDoubleSpinBox* conf_;
    QSpinBox* timeout_;
    QStackedWidget* stack_;
    QLabel *warn_, *pythonLabel_;
};

}  // namespace lablee
