#include "AugmentDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

#include <memory>

#include "JobDialog.h"
#include "formats/Formats.h"

#include "UiUtil.h"

namespace lablee {

static QDoubleSpinBox* spinFor(const AugParam& p, double value) {
    auto* s = new QDoubleSpinBox;
    s->setRange(p.min, p.max);
    s->setDecimals(p.decimals);
    s->setSingleStep(p.decimals == 0 ? 1 : std::pow(10.0, -p.decimals + 1));
    s->setPrefix(p.label + "  ");
    s->setValue(value);
    s->setToolTip(p.label);
    return s;
}

AugmentDialog::AugmentDialog(Project& project, const QString& currentImage, QWidget* parent)
    : QDialog(parent), proj_(project), image_(currentImage) {
    setWindowTitle(tr("Augment dataset"));
    fitToScreen(this, QSize(1240, 780));
    auto* root = new QVBoxLayout(this);
    auto* split = new QSplitter;
    root->addWidget(split, 1);

    // left: step table
    auto* left = new QWidget;
    auto* ll = new QVBoxLayout(left);
    ll->setContentsMargins(0, 0, 0, 0);
    auto* top = new QHBoxLayout;
    preset_ = new QComboBox;
    preset_->addItems({tr("Presets..."), tr("Light"), tr("Medium"), tr("Heavy"), tr("None")});
    auto* save = new QPushButton(tr("Save pipeline..."));
    auto* load = new QPushButton(tr("Load pipeline..."));
    top->addWidget(preset_); top->addStretch(); top->addWidget(save); top->addWidget(load);
    ll->addLayout(top);

    table_ = new QTableWidget(augCatalog().size(), 5);
    table_->setHorizontalHeaderLabels({tr("Transform"), tr("Group"), tr("Probability"), tr("Parameter"), tr("Parameter")});
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    table_->verticalHeader()->hide();
    table_->setSelectionMode(QAbstractItemView::NoSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (int r = 0; r < augCatalog().size(); ++r) {
        const AugSpec& s = augCatalog()[r];
        auto* it = new QTableWidgetItem(s.name);
        it->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
        it->setCheckState(Qt::Unchecked);
        it->setToolTip(s.help);
        table_->setItem(r, 0, it);
        auto* g = new QTableWidgetItem(s.group);
        g->setFlags(Qt::ItemIsEnabled);
        table_->setItem(r, 1, g);
        auto* prob = new QDoubleSpinBox;
        prob->setRange(0, 1); prob->setSingleStep(0.05); prob->setDecimals(2); prob->setValue(0.5);
        table_->setCellWidget(r, 2, prob);
        for (int k = 0; k < s.params.size(); ++k) table_->setCellWidget(r, 3 + k, spinFor(s.params[k], s.params[k].def));
    }
    for (int col : {3, 4}) {  // header ResizeToContents does not look at cell widgets, which clipped the prefixes
        int wmax = 120;
        for (int r = 0; r < table_->rowCount(); ++r)
            if (QWidget* cw = table_->cellWidget(r, col)) wmax = std::max(wmax, cw->sizeHint().width());
        table_->horizontalHeader()->setSectionResizeMode(col, QHeaderView::Interactive);
        table_->setColumnWidth(col, wmax + 4);
    }
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    table_->setColumnWidth(2, 92);
    ll->addWidget(table_, 1);
    split->addWidget(left);

    // right: preview + output
    auto* right = new QWidget;
    auto* rl = new QVBoxLayout(right);
    view_ = new QLabel(tr("Press Preview to apply the selected transforms to the current image."));
    view_->setAlignment(Qt::AlignCenter);
    view_->setMinimumSize(380, 300);
    view_->setWordWrap(true);
    rl->addWidget(view_, 1);
    auto* pv = new QPushButton(tr("Preview (new random draw)"));
    rl->addWidget(pv);
    auto* form = new QFormLayout;
    out_ = new QLineEdit(proj_.imageDir + "/augmented");
    auto* browse = new QPushButton(tr("Browse..."));
    auto* orow = new QHBoxLayout;
    orow->addWidget(out_); orow->addWidget(browse);
    format_ = new QComboBox;
    for (const FormatInfo& f : formatsForTask(proj_.task)) if (f.perImage && f.id != "lablee") format_->addItem(f.name, f.id);
    const int d = format_->findData(proj_.formats.value(0));
    if (d >= 0) format_->setCurrentIndex(d);
    copies_ = new QSpinBox;
    copies_->setRange(1, 100); copies_->setValue(3);
    seed_ = new QSpinBox;
    seed_->setRange(0, 999999);
    keep_ = new QCheckBox(tr("Also write the original images"));
    keep_->setChecked(true);
    form->addRow(tr("Output folder"), orow);
    form->addRow(tr("Label format"), format_);
    form->addRow(tr("Copies per image"), copies_);
    form->addRow(tr("Seed"), seed_);
    form->addRow(keep_);
    rl->addLayout(form);
    split->addWidget(right);
    split->setStretchFactor(0, 7);
    split->setStretchFactor(1, 3);
    split->setSizes({760, 360});

    auto* bb = new QDialogButtonBox;
    auto* gen = bb->addButton(tr("Generate dataset"), QDialogButtonBox::AcceptRole);
    bb->addButton(QDialogButtonBox::Close);
    root->addWidget(bb);

    setPipeline(pipelineFromJson(QSettings().value("aug/pipeline").toByteArray()));
    connect(preset_, &QComboBox::activated, this, [this](int i) {
        const QStringList names = {"", "light", "medium", "heavy", "none"};
        if (i <= 0) return;
        setPipeline(i == 4 ? defaultPipeline() : presetPipeline(names[i]));
        preset_->setCurrentIndex(0);
    });
    connect(save, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getSaveFileName(this, tr("Save pipeline"), "augmentations.json", "JSON (*.json)");
        QFile f(p);
        if (!p.isEmpty() && f.open(QIODevice::WriteOnly)) f.write(pipelineToJson(pipeline()));
    });
    connect(load, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, tr("Load pipeline"), {}, "JSON (*.json)");
        QFile f(p);
        if (!p.isEmpty() && f.open(QIODevice::ReadOnly)) setPipeline(pipelineFromJson(f.readAll()));
    });
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getExistingDirectory(this, tr("Output folder"), out_->text());
        if (!p.isEmpty()) out_->setText(p);
    });
    connect(pv, &QPushButton::clicked, this, [this] { preview(); });
    connect(gen, &QPushButton::clicked, this, [this] { generate(); });
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QVector<AugStep> AugmentDialog::pipeline() const {
    QVector<AugStep> out;
    for (int r = 0; r < augCatalog().size(); ++r) {
        const AugSpec& s = augCatalog()[r];
        AugStep st;
        st.id = s.id;
        st.enabled = table_->item(r, 0)->checkState() == Qt::Checked;
        st.prob = static_cast<QDoubleSpinBox*>(table_->cellWidget(r, 2))->value();
        for (int k = 0; k < s.params.size(); ++k) st.params[s.params[k].key] = static_cast<QDoubleSpinBox*>(table_->cellWidget(r, 3 + k))->value();
        out << st;
    }
    return out;
}

void AugmentDialog::setPipeline(const QVector<AugStep>& p) {
    for (int r = 0; r < augCatalog().size() && r < p.size(); ++r) {
        const AugSpec& s = augCatalog()[r];
        table_->item(r, 0)->setCheckState(p[r].enabled ? Qt::Checked : Qt::Unchecked);
        static_cast<QDoubleSpinBox*>(table_->cellWidget(r, 2))->setValue(p[r].prob);
        for (int k = 0; k < s.params.size(); ++k) static_cast<QDoubleSpinBox*>(table_->cellWidget(r, 3 + k))->setValue(p[r].params.value(s.params[k].key, s.params[k].def));
    }
}

bool AugmentDialog::loadSample(const QString& path, Sample& s) const {
    ImageDoc d;
    if (!proj_.hasLabels(path) && path != image_) return false;
    if (!const_cast<Project&>(proj_).loadDoc(path, d)) return false;
    QImageReader r(path);
    r.setAutoTransform(true);
    s.image = r.read();
    s.items = d.items;
    return !s.image.isNull();
}

void AugmentDialog::preview() {
    Sample s;
    if (image_.isEmpty() || !loadSample(image_, s)) { view_->setText(tr("Open an image first.")); return; }
    std::mt19937 rng(seed_->value() + (++previewCounter_) * 7919u);
    QStringList labeled;
    for (const QString& p : proj_.images) if (proj_.hasLabels(p)) labeled << p;
    SampleProvider other = [&](Sample& o) {
        if (labeled.isEmpty()) return false;
        return loadSample(labeled[std::uniform_int_distribution<int>(0, labeled.size() - 1)(rng)], o);
    };
    Sample a = augment(s, pipeline(), rng, other);
    QImage img = a.image.convertToFormat(QImage::Format_ARGB32);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    for (const Annotation& an : a.items) {
        p.setPen(QPen(proj_.labels.color(an.classId), std::max(2.0, img.width() / 400.0)));
        p.setBrush(Qt::NoBrush);
        QPolygonF pg;
        for (const QPointF& q : an.type == ShapeType::Cuboid ? an.pts.mid(0, 4) : an.outline()) pg << q;
        p.drawPolygon(pg);
        if (an.type == ShapeType::Cuboid && an.pts.size() == 8) {
            QPolygonF back;
            for (int i = 4; i < 8; ++i) back << an.pts[i];
            p.drawPolygon(back);
            for (int i = 0; i < 4; ++i) p.drawLine(an.pts[i], an.pts[i + 4]);
        }
    }
    p.end();
    view_->setPixmap(QPixmap::fromImage(img).scaled(view_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void AugmentDialog::generate() {
    QSettings().setValue("aug/pipeline", pipelineToJson(pipeline()));
    bool any = false;
    for (const AugStep& s : pipeline()) any |= s.enabled;
    if (!any) { QMessageBox::information(this, tr("Nothing selected"), tr("Tick at least one transform.")); return; }
    AugJobOptions o;
    o.format = format_->currentData().toString();
    o.outDir = out_->text();
    o.copies = copies_->value();
    o.seed = seed_->value();
    o.keepOriginals = keep_->isChecked();
    o.pipeline = pipeline();
    auto snap = std::make_shared<Project>(proj_);
    QString err;
    const JobOutcome outcome = runJob(this, tr("Generating augmented dataset..."), [snap, o](const JobRunner::Progress& progress, QString* e) {
        return runAugmentJob(*snap, o, e, progress);
    }, &err);
    if (outcome == JobOutcome::Cancelled) return;
    const bool ok = outcome == JobOutcome::Ok;
    if (ok) QMessageBox::information(this, tr("Done"), tr("Augmented dataset written to\n%1").arg(o.outDir));
    else QMessageBox::warning(this, tr("Failed"), err);
}

}  // namespace lablee
