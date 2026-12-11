#include "ModelsDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "UiUtil.h"

namespace lablee {

ModelsDialog::ModelsDialog(const QString& testImage, const LabelSet& labels, QWidget* parent)
    : QDialog(parent), testImage_(testImage), labels_(labels) {
    setWindowTitle(tr("Teacher models"));
    fitToScreen(this, QSize(980, 720));
    profiles_ = ModelProfile::loadAll();

    auto* root = new QVBoxLayout(this);
    auto* split = new QSplitter;
    root->addWidget(split, 1);

    // left: profile list
    auto* left = new QWidget;
    auto* ll = new QVBoxLayout(left);
    ll->setContentsMargins(0, 0, 0, 0);
    list_ = new QListWidget;
    ll->addWidget(list_);
    auto* lb = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add"));
    auto* dup = new QPushButton(tr("Duplicate"));
    auto* del = new QPushButton(tr("Remove"));
    lb->addWidget(add); lb->addWidget(dup); lb->addWidget(del);
    ll->addLayout(lb);
    split->addWidget(left);

    // right: editor
    auto* right = new QWidget;
    auto* rl = new QVBoxLayout(right);
    auto* common = new QFormLayout;
    name_ = new QLineEdit;
    kind_ = new QComboBox;
    kind_->addItem(tr("Local command (optional virtual environment)"), int(ModelProfile::Local));
    kind_->addItem(tr("Remote HTTP endpoint"), int(ModelProfile::Remote));
    conf_ = new QDoubleSpinBox;
    conf_->setRange(0, 1); conf_->setSingleStep(0.05); conf_->setDecimals(2);
    timeout_ = new QSpinBox;
    timeout_->setRange(5, 3600); timeout_->setSuffix(" s");
    common->addRow(tr("Name"), name_);
    common->addRow(tr("Type"), kind_);
    common->addRow(tr("Min confidence"), conf_);
    common->addRow(tr("Timeout"), timeout_);
    rl->addLayout(common);

    stack_ = new QStackedWidget;
    // local page
    auto* lp = new QWidget;
    auto* lf = new QFormLayout(lp);
    venv_ = new QLineEdit;
    venv_->setPlaceholderText(tr("Path of the venv folder"));
    auto* vb = new QPushButton(tr("Browse..."));
    auto* vrow = new QHBoxLayout;
    vrow->addWidget(venv_); vrow->addWidget(vb);
    pythonLabel_ = new QLabel;
    pythonLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    workDir_ = new QLineEdit;
    workDir_->setPlaceholderText(tr("Optional working directory"));
    setup_ = new QPlainTextEdit;
    setup_->setPlaceholderText(tr("One command per line, run in order with the button below.\n{sys_python} -m venv {venv}\n{python} -m pip install ultralytics"));
    setup_->setMaximumHeight(100);
    command_ = new QLineEdit;
    command_->setPlaceholderText(tr("{python} teacher.py --image {image} --out {output} --conf {conf}"));
    env_ = new QPlainTextEdit;
    env_->setPlaceholderText(tr("KEY=VALUE per line, for example HF_TOKEN=${HF_TOKEN}"));
    env_->setMaximumHeight(60);
    outFormat_ = new QComboBox;
    for (const char* f : {"lablee", "yolo", "yolo-seg", "yolo-obb", "voc", "dota"}) outFormat_->addItem(f);
    lf->setContentsMargins(0, 0, 0, 0);
    auto* help = new QLabel(tr("Placeholders: {python} {sys_python} {venv} {image} {output} {conf} {classes} {workdir}. "
                               "Without {output} the command's stdout is used. Commands run without a shell."));
    help->setWordWrap(true);
    lf->addRow(tr("Virtual env"), vrow);
    lf->addRow(QString(), pythonLabel_);
    lf->addRow(tr("Working dir"), workDir_);
    lf->addRow(tr("Setup commands"), setup_);
    lf->addRow(tr("Command"), command_);
    lf->addRow(tr("Environment"), env_);
    lf->addRow(tr("Output format"), outFormat_);
    lf->addRow(help);
    stack_->addWidget(lp);
    // remote page
    auto* rp = new QWidget;
    auto* rf = new QFormLayout(rp);
    url_ = new QLineEdit;
    url_->setPlaceholderText(tr("https://host/predict?api_key=${MY_KEY}"));
    method_ = new QComboBox;
    method_->addItems({"POST", "PUT"});
    bodyMode_ = new QComboBox;
    bodyMode_->addItem(tr("Multipart form (file field)"), "multipart");
    bodyMode_->addItem(tr("JSON with base64 image"), "base64json");
    bodyMode_->addItem(tr("Raw image bytes"), "raw");
    fileField_ = new QLineEdit;
    fileField_->setText("file");
    headers_ = new QPlainTextEdit;
    headers_->setPlaceholderText(tr("Name: value per line, for example\nAuthorization: Bearer ${MY_API_KEY}\nx-api-key: ${MY_KEY}"));
    headers_->setMaximumHeight(90);
    extra_ = new QPlainTextEdit;
    extra_->setPlaceholderText(tr("KEY=VALUE per line sent as form fields or JSON keys, for example confidence={conf}"));
    extra_->setMaximumHeight(70);
    rf->setContentsMargins(0, 0, 0, 0);
    rf->addRow(tr("URL"), url_);
    rf->addRow(tr("Method"), method_);
    rf->addRow(tr("Body"), bodyMode_);
    rf->addRow(tr("File / image field"), fileField_);
    rf->addRow(tr("Headers"), headers_);
    rf->addRow(tr("Extra fields"), extra_);
    auto* rhelp = new QLabel(tr("Responses accepted: Lablee JSON, or a list under predictions / detections / objects / results with boxes as "
                                "bbox [x1,y1,x2,y2], x1..y2, xmin..ymax, or center x,y,width,height; polygons; rbox [cx,cy,w,h,deg]."));
    rhelp->setWordWrap(true);
    rf->addRow(rhelp);
    stack_->addWidget(rp);
    // One label column for all three forms so the fields line up whichever page is shown.
    int labelW = 0;
    for (QFormLayout* f : {common, lf, rf})
        for (int r = 0; r < f->rowCount(); ++r)
            if (QLayoutItem* it = f->itemAt(r, QFormLayout::LabelRole)) if (it->widget()) labelW = std::max(labelW, it->widget()->sizeHint().width());
    for (QFormLayout* f : {common, lf, rf})
        for (int r = 0; r < f->rowCount(); ++r)
            if (QLayoutItem* it = f->itemAt(r, QFormLayout::LabelRole)) if (it->widget()) it->widget()->setMinimumWidth(labelW);
    rl->addWidget(stack_);

    warn_ = new QLabel;
    warn_->setWordWrap(true);
    warn_->setProperty("role", "warning");  // colored by the theme, in both modes
    rl->addWidget(warn_);

    auto* actions = new QHBoxLayout;
    auto* tmpl = new QPushButton(tr("Fill from template"));
    auto* menu = new QMenu(tmpl);
    menu->addAction(tr("Ultralytics YOLO in its own venv"), this, [this] { fillTemplate(0); });
    menu->addAction(tr("Generic HTTP detector with bearer key"), this, [this] { fillTemplate(1); });
    tmpl->setMenu(menu);
    auto* setupBtn = new QPushButton(tr("Run setup"));
    auto* testBtn = new QPushButton(tr("Test on current image"));
    actions->addWidget(tmpl); actions->addWidget(setupBtn); actions->addWidget(testBtn); actions->addStretch();
    rl->addLayout(actions);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(2000);
    rl->addWidget(log_, 1);
    auto* scroll = new QScrollArea;  // the editor scrolls instead of forcing a tall dialog on small screens or large fonts
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(right);
    split->addWidget(scroll);
    split->setStretchFactor(1, 1);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Close);
    root->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, [this] { store(); ModelProfile::saveAll(profiles_); accept(); });
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(kind_, &QComboBox::currentIndexChanged, this, [this](int i) { stack_->setCurrentIndex(i); });
    connect(vb, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Virtual environment folder"), venv_->text());
        if (!d.isEmpty()) venv_->setText(d);
    });
    auto refreshPython = [this] {
        pythonLabel_->setText(venv_->text().isEmpty() ? tr("Python: system (%1)").arg(ModelRunner::systemPython())
                                                      : tr("Python: %1").arg(ModelRunner::venvPython(venv_->text())));
    };
    connect(venv_, &QLineEdit::textChanged, this, refreshPython);
    for (QPlainTextEdit* e : {headers_, env_, extra_}) connect(e, &QPlainTextEdit::textChanged, this, [this] { updateWarning(); });
    connect(url_, &QLineEdit::textChanged, this, [this] { updateWarning(); });

    connect(list_, &QListWidget::currentRowChanged, this, [this](int r) { store(); load(r); });
    connect(add, &QPushButton::clicked, this, [this] {
        store();
        ModelProfile p;
        p.name = tr("Model %1").arg(profiles_.size() + 1);
        profiles_ << p;
        refreshList();
        list_->setCurrentRow(profiles_.size() - 1);
    });
    connect(dup, &QPushButton::clicked, this, [this] {
        if (cur_ < 0) return;
        store();
        ModelProfile p = profiles_[cur_];
        p.name += tr(" copy");
        profiles_ << p;
        refreshList();
        list_->setCurrentRow(profiles_.size() - 1);
    });
    connect(del, &QPushButton::clicked, this, [this] {
        if (cur_ < 0) return;
        profiles_.removeAt(cur_);
        cur_ = -1;
        refreshList();
        list_->setCurrentRow(std::min(int(profiles_.size()) - 1, 0));
        if (profiles_.isEmpty()) load(-1);
    });
    connect(setupBtn, &QPushButton::clicked, this, [this] { runSetup(); });
    connect(testBtn, &QPushButton::clicked, this, [this] { runTest(); });

    if (profiles_.isEmpty()) { ModelProfile first; first.name = tr("Model 1"); profiles_ << first; }  // start with a usable form
    refreshList();
    list_->setCurrentRow(0);
}

void ModelsDialog::refreshList() {
    list_->blockSignals(true);
    list_->clear();
    for (const ModelProfile& p : profiles_) list_->addItem(p.name + (p.kind == ModelProfile::Remote ? tr("  (remote)") : tr("  (local)")));
    list_->blockSignals(false);
}

void ModelsDialog::load(int row) {
    cur_ = row;
    loading_ = true;
    const bool has = row >= 0 && row < profiles_.size();
    setEnabled(true);
    stack_->setEnabled(has);
    if (!has) { cur_ = -1; loading_ = false; return; }
    const ModelProfile& p = profiles_[row];
    name_->setText(p.name);
    kind_->setCurrentIndex(p.kind == ModelProfile::Local ? 0 : 1);
    stack_->setCurrentIndex(p.kind == ModelProfile::Local ? 0 : 1);
    conf_->setValue(p.confidence);
    timeout_->setValue(p.timeoutSec);
    venv_->setText(p.venvDir);
    workDir_->setText(p.workDir);
    setup_->setPlainText(p.setupCommands);
    command_->setText(p.command);
    env_->setPlainText(p.envVars);
    outFormat_->setCurrentText(p.outputFormat);
    url_->setText(p.url);
    method_->setCurrentText(p.method);
    bodyMode_->setCurrentIndex(std::max(0, bodyMode_->findData(p.bodyMode)));
    fileField_->setText(p.fileField);
    headers_->setPlainText(p.headers);
    extra_->setPlainText(p.extraFields);
    loading_ = false;
    updateWarning();
    pythonLabel_->setText(p.venvDir.isEmpty() ? tr("Python: system (%1)").arg(ModelRunner::systemPython())
                                              : tr("Python: %1").arg(ModelRunner::venvPython(p.venvDir)));
}

void ModelsDialog::store() {
    if (loading_ || cur_ < 0 || cur_ >= profiles_.size()) return;
    ModelProfile& p = profiles_[cur_];
    p.name = name_->text().trimmed().isEmpty() ? p.name : name_->text().trimmed();
    p.kind = ModelProfile::Kind(kind_->currentData().toInt());
    p.confidence = conf_->value();
    p.timeoutSec = timeout_->value();
    p.venvDir = venv_->text().trimmed();
    p.workDir = workDir_->text().trimmed();
    p.setupCommands = setup_->toPlainText();
    p.command = command_->text().trimmed();
    p.envVars = env_->toPlainText();
    p.outputFormat = outFormat_->currentText();
    p.url = url_->text().trimmed();
    p.method = method_->currentText();
    p.bodyMode = bodyMode_->currentData().toString();
    p.fileField = fileField_->text().trimmed();
    p.headers = headers_->toPlainText();
    p.extraFields = extra_->toPlainText();
    if (QListWidgetItem* it = list_->item(cur_)) it->setText(p.name + (p.kind == ModelProfile::Remote ? tr("  (remote)") : tr("  (local)")));
}

void ModelsDialog::updateWarning() {
    static const QRegularExpression secretWord(R"((bearer|token|api[-_]?key|authorization|secret|password))", QRegularExpression::CaseInsensitiveOption);
    QString risky;
    for (const QString& t : {headers_->toPlainText(), env_->toPlainText(), extra_->toPlainText(), url_->text()})
        for (const QString& line : t.split('\n'))
            if (secretWord.match(line).hasMatch() && !line.contains("${")) risky = line.trimmed();
    warn_->setText(risky.isEmpty() ? QString()
                                   : tr("This looks like a literal secret: \"%1\". Write ${ENV_NAME} instead and set the variable in your shell; "
                                        "literal values are saved in plain text in your Lablee settings file.").arg(risky.left(60)));
}

void ModelsDialog::log(const QString& s) {
    log_->moveCursor(QTextCursor::End);
    log_->insertPlainText(s);
    log_->moveCursor(QTextCursor::End);
}

void ModelsDialog::runSetup() {
    store();
    if (cur_ < 0) return;
    setCursor(Qt::BusyCursor);
    QString err;
    const bool ok = ModelRunner::runSetup(profiles_[cur_], [this](const QString& s) { log(s); }, &err);
    unsetCursor();
    if (!ok) log("\n" + err + "\n");
}

void ModelsDialog::runTest() {
    store();
    if (cur_ < 0) return;
    if (testImage_.isEmpty()) { log(tr("Open an image first to test.\n")); return; }
    setCursor(Qt::BusyCursor);
    LabelSet ls = labels_;
    const ModelResult r = ModelRunner::predict(profiles_[cur_], testImage_, ls, true);
    unsetCursor();
    if (!r.ok) { log(tr("Test failed:\n%1\n").arg(r.error)); return; }
    QStringList names;
    for (const Annotation& a : r.items) names << QString("%1 %2").arg(ls.name(a.classId)).arg(a.score >= 0 ? QString::number(a.score, 'f', 2) : "-");
    log(tr("OK: %1 objects. %2\n%3\n").arg(r.items.size()).arg(r.log, names.join(", ")));
}

void ModelsDialog::fillTemplate(int which) {
    if (cur_ < 0) { log(tr("Add a profile first.\n")); return; }
    loading_ = true;
    if (which == 0) {
        kind_->setCurrentIndex(0);
        stack_->setCurrentIndex(0);
        venv_->setText(QDir::homePath() + "/.lablee/venvs/ultralytics");
        setup_->setPlainText("{sys_python} -m venv {venv}\n{python} -m pip install --upgrade pip ultralytics");
        command_->setText("{python} /path/to/Lablee/examples/teacher_ultralytics.py --weights yolo11x.pt --image {image} --out {output} --conf {conf}");
        outFormat_->setCurrentText("lablee");
    } else {
        kind_->setCurrentIndex(1);
        stack_->setCurrentIndex(1);
        url_->setText("https://your-host/predict");
        headers_->setPlainText("Authorization: Bearer ${MY_API_KEY}");
        extra_->setPlainText("confidence={conf}");
        bodyMode_->setCurrentIndex(0);
    }
    loading_ = false;
    updateWarning();
}

}  // namespace lablee
