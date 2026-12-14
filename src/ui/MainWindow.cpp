#include "MainWindow.h"

#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <QButtonGroup>
#include <QRadioButton>

#include "AugmentDialog.h"
#include <memory>

#include "Hotkeys.h"
#include "ImageListModel.h"
#include "JobDialog.h"
#include "ValidateDialog.h"
#include "ModelsDialog.h"
#include "Theme.h"
#include "UiUtil.h"
#include "ai/ModelRunner.h"
#include "formats/Formats.h"

namespace lablee {

static ShapeType shapeOf(Canvas::Tool t) {
    switch (t) {
        case Canvas::Tool::Oriented: return ShapeType::OrientedBox;
        case Canvas::Tool::Polygon: return ShapeType::Polygon;
        case Canvas::Tool::Cuboid: return ShapeType::Cuboid;
        default: return ShapeType::Box;
    }
}

static QIcon swatch(const QColor& c) {
    QPixmap pm(14, 14);
    pm.fill(c);
    return QIcon(pm);
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setAcceptDrops(true);
    setWindowIcon(Theme::appIcon());
    cache_.setBudget(qint64(QSettings().value("cache/mb", 512).toInt()) * 1024 * 1024);
    loader_ = new ImageLoader(&cache_, this);
    connect(loader_, &ImageLoader::loaded, this, &MainWindow::onImageLoaded);
    canvas_ = new Canvas;
    canvas_->setLabels(&proj_.labels);
    connect(canvas_, &Canvas::openFolderRequested, this, [this] { chooseDir(); });
    connect(canvas_, &Canvas::classRequired, this, [this] {
        statusBar()->showMessage(tr("Add a class first, then draw again."), 6000);
        addClass();
    });
    setCentralWidget(canvas_);

    posLabel_ = new QLabel;
    sizeLabel_ = new QLabel;
    zoomLabel_ = new QLabel;
    countLabel_ = new QLabel;
    for (QLabel* l : {countLabel_, sizeLabel_, posLabel_, zoomLabel_}) { l->setMinimumWidth(90); statusBar()->addPermanentWidget(l); }

    buildActions();
    buildDocks();
    buildMenusAndToolbars();

    connect(&Theme::instance(), &Theme::changed, this, &MainWindow::refreshIcons);
    connect(canvas_, &Canvas::modified, this, [this] {
        dirty_ = true;
        refreshAnnotations();
        refreshTitle();
    });
    connect(canvas_, &Canvas::selectionChanged, this, [this](int i) {
        blockSignals_ = true;
        annList_->setCurrentRow(i);
        blockSignals_ = false;
    });
    connect(canvas_, &Canvas::cursorMoved, this, [this](const QPointF& p) {
        posLabel_->setText(QString("%1, %2").arg(qRound(p.x())).arg(qRound(p.y())));
    });
    connect(canvas_, &Canvas::zoomChanged, this, [this](double s) { zoomLabel_->setText(QString("%1%").arg(qRound(s * 100))); });
    connect(canvas_, &Canvas::historyChanged, this, [this] {
        actUndo_->setEnabled(canvas_->canUndo());
        actRedo_->setEnabled(canvas_->canRedo());
    });

    QSettings s;
    restoreGeometry(s.value("window/geometry").toByteArray());
    restoreState(s.value("window/state").toByteArray());
    if (!s.contains("window/geometry")) fitToScreen(this, QSize(1280, 800));

    auto updateHint = [this] {
        canvas_->setEmptyHint(tr("Open a folder of images (%1) or drop images here")
                                  .arg(HotkeyManager::instance().current("file.open_dir").toString(QKeySequence::NativeText)));
    };
    updateHint();
    connect(&HotkeyManager::instance(), &HotkeyManager::changed, this, updateHint);
    refreshTools();
    refreshTitle();
    statusBar()->showMessage(tr("Open a directory of images to begin (Ctrl+U)"));
}

QAction* MainWindow::makeAction(const QString& id, const QString& text, const QString& icon, const QString& key) {
    auto* a = new QAction(text, this);
    if (!icon.isEmpty()) { iconNames_[a] = icon; a->setIcon(Theme::instance().icon(icon)); }
    HotkeyManager::instance().add(id, a, QKeySequence(key));
    addAction(a);
    acts_[id] = a;
    return a;
}

void MainWindow::buildActions() {
    auto act = [this](const QString& id, const QString& text, const QString& icon, const QString& key,
                      std::function<void()> fn) {
        QAction* a = makeAction(id, text, icon, key);
        connect(a, &QAction::triggered, this, [fn] { fn(); });
        return a;
    };
    act("file.open_dir", tr("Open directory..."), "open-dir", "Ctrl+U", [this] { chooseDir(); });
    act("file.open_image", tr("Open image..."), "open-file", "Ctrl+O", [this] { chooseImage(); });
    act("file.out_dir", tr("Set output directory..."), "", "Ctrl+Shift+O", [this] { chooseOutDir(); });
    actSave_ = act("file.save", tr("Save"), "save", "Ctrl+S", [this] { saveCurrent(); });
    act("file.export", tr("Export dataset..."), "export", "Ctrl+E", [this] { exportDataset(); });
    act("file.import_coco", tr("Import COCO annotations..."), "", "", [this] { importCoco(); });
    act("file.quit", tr("Quit"), "", "Ctrl+Q", [this] { close(); });

    act("nav.prev", tr("Previous image"), "prev", "A", [this] { stepImage(-1); });
    act("nav.next", tr("Next image"), "next", "D", [this] { stepImage(1); });

    toolGroup_ = new QActionGroup(this);
    struct T { Canvas::Tool tool; QString id, text, icon, key; };
    const T tools[] = {{Canvas::Tool::Select, "tool.select", tr("Select / edit"), "select", "V"},
                       {Canvas::Tool::Box, "tool.box", tr("Bounding box"), "box", "W"},
                       {Canvas::Tool::Oriented, "tool.obb", tr("Oriented box (3 clicks)"), "obb", "R"},
                       {Canvas::Tool::Polygon, "tool.polygon", tr("Polygon / mask"), "polygon", "P"},
                       {Canvas::Tool::Cuboid, "tool.cuboid", tr("3D cuboid, projected (drag front face, click for depth)"), "cuboid", "C"}};
    for (const T& t : tools) {
        QAction* a = makeAction(t.id, t.text, t.icon, t.key);
        a->setCheckable(true);
        toolGroup_->addAction(a);
        toolActions_[t.tool] = a;
        const Canvas::Tool tool = t.tool;
        connect(a, &QAction::triggered, this, [this, tool] {
            if (tool != Canvas::Tool::Select && proj_.labels.names.isEmpty() && !proj_.images.isEmpty()) addClass();  // a shape needs a class
            canvas_->setTool(tool);
            if (tool == Canvas::Tool::Cuboid) statusBar()->showMessage(tr("Projected cuboid: eight image-space corners. No depth, camera calibration or world coordinates are stored."), 8000);
        });
    }
    toolActions_[Canvas::Tool::Select]->setChecked(true);

    actUndo_ = act("edit.undo", tr("Undo"), "undo", "Ctrl+Z", [this] { canvas_->undo(); });
    actRedo_ = act("edit.redo", tr("Redo"), "redo", "Ctrl+Shift+Z", [this] { canvas_->redo(); });
    actUndo_->setEnabled(false);
    actRedo_->setEnabled(false);
    act("edit.delete", tr("Delete selected"), "delete", "Del", [this] { canvas_->removeSelected(); });
    act("edit.duplicate", tr("Duplicate selected"), "copy", "Ctrl+D", [this] { canvas_->duplicateSelected(); });
    act("edit.difficult", tr("Toggle difficult flag"), "", "Ctrl+H", [this] { canvas_->toggleDifficult(); });
    act("edit.cancel", tr("Cancel current shape"), "", "Esc", [this] { canvas_->cancel(); });
    act("edit.finish", tr("Finish polygon"), "", "Return", [this] { canvas_->finish(); });
    act("edit.next_ann", tr("Select next annotation"), "", "Tab", [this] { canvas_->selectNext(1); });
    act("edit.prev_ann", tr("Select previous annotation"), "", "Shift+Tab", [this] { canvas_->selectNext(-1); });

    act("view.zoom_in", tr("Zoom in"), "zoom-in", "Ctrl+=", [this] { canvas_->zoomIn(); });
    act("view.zoom_out", tr("Zoom out"), "zoom-out", "Ctrl+-", [this] { canvas_->zoomOut(); });
    act("view.fit", tr("Fit to window"), "fit", "Ctrl+0", [this] { canvas_->fit(); });
    act("view.actual", tr("Actual size"), "", "Ctrl+1", [this] { canvas_->actualSize(); });
    QAction* fill = makeAction("view.fill", tr("Fill shapes"), "", "F");
    fill->setCheckable(true); fill->setChecked(true);
    connect(fill, &QAction::toggled, canvas_, &Canvas::setFill);
    QAction* lab = makeAction("view.labels", tr("Show labels"), "", "T");
    lab->setCheckable(true); lab->setChecked(true);
    connect(lab, &QAction::toggled, canvas_, &Canvas::setShowLabels);
    act("view.theme", tr("Cycle theme (system / light / dark)"), "theme", "Ctrl+Shift+T", [] {
        Theme& t = Theme::instance();
        t.setMode(Theme::Mode((int(t.mode()) + 1) % 3));
    });

    act("ai.autolabel", tr("Auto-label with teacher model..."), "autolabel", "Ctrl+L", [this] { autoLabel(); });
    act("ai.models", tr("Teacher models (venv, command, remote API)..."), "", "", [this] { manageModels(); });
    act("data.validate", tr("Validate dataset..."), "", "Ctrl+Shift+V", [this] { openValidate(); });
    act("settings.cache", tr("Image cache size..."), "", "", [this] { setCacheSize(); });
    act("data.augment", tr("Augment dataset..."), "augment", "Ctrl+G", [this] { augmentDialog(); });
    act("project.formats", tr("Output formats..."), "", "", [this] { editFormats(); });
    act("project.class_up", tr("Move class up"), "arrow-up", "Alt+Up", [this] { moveCurrentClass(-1); });
    act("project.class_down", tr("Move class down"), "arrow-down", "Alt+Down", [this] { moveCurrentClass(1); });
    act("project.add_class", tr("Add class..."), "", "N", [this] { addClass(); });
    act("project.rename_class", tr("Rename current class..."), "", "", [this] { renameClass(); });
    act("project.import_classes", tr("Import classes from text file..."), "", "", [this] { importClasses(); });
    act("settings.hotkeys", tr("Keyboard shortcuts..."), "keyboard", "Ctrl+K", [this] { HotkeyDialog(this).exec(); });
    act("help.about", tr("About Lablee"), "", "", [this] { about(); });
    act("help.github", tr("Lablee on GitHub"), "", "", [] { QDesktopServices::openUrl(QUrl("https://github.com/eulercodes/Lablee")); });

    for (int i = 1; i <= 9; ++i)
        act(QString("class.%1").arg(i), tr("Use class %1").arg(i), "", QString::number(i),
            [this, i] { setCurrentClass(i - 1); });
}

void MainWindow::buildMenusAndToolbars() {
    auto add = [this](QMenu* m, std::initializer_list<const char*> ids) {
        for (const char* id : ids) { if (!*id) m->addSeparator(); else m->addAction(acts_[id]); }
    };
    add(menuBar()->addMenu(tr("&File")), {"file.open_dir", "file.open_image", "file.out_dir", "", "file.save", "file.export", "file.import_coco", "", "file.quit"});
    add(menuBar()->addMenu(tr("&Edit")), {"edit.undo", "edit.redo", "", "edit.delete", "edit.duplicate", "edit.difficult", "",
                                        "edit.next_ann", "edit.prev_ann", "edit.cancel", "edit.finish"});
    QMenu* tools = menuBar()->addMenu(tr("&Tools"));
    for (auto it = toolActions_.begin(); it != toolActions_.end(); ++it) tools->addAction(it.value());
    tools->addSeparator();
    add(tools, {"ai.autolabel", "ai.models", "data.augment", "data.validate", "", "project.add_class", "project.rename_class", "project.class_up", "project.class_down", "project.import_classes", "", "project.formats"});

    QMenu* view = menuBar()->addMenu(tr("&View"));
    add(view, {"view.zoom_in", "view.zoom_out", "view.fit", "view.actual", "", "view.fill", "view.labels", ""});
    QMenu* theme = view->addMenu(tr("Theme"));
    auto* grp = new QActionGroup(this);
    const QPair<QString, Theme::Mode> modes[] = {{tr("System"), Theme::System}, {tr("Light"), Theme::Light}, {tr("Dark"), Theme::Dark}};
    for (const auto& m : modes) {
        QAction* a = theme->addAction(m.first);
        a->setCheckable(true);
        a->setChecked(Theme::instance().mode() == m.second);
        grp->addAction(a);
        const Theme::Mode mode = m.second;
        connect(a, &QAction::triggered, this, [mode] { Theme::instance().setMode(mode); });
        connect(&Theme::instance(), &Theme::changed, a, [a, mode] { a->setChecked(Theme::instance().mode() == mode); });
    }
    view->addAction(acts_["view.theme"]);
    view->addSeparator();
    for (QDockWidget* d : findChildren<QDockWidget*>()) view->addAction(d->toggleViewAction());

    add(menuBar()->addMenu(tr("&Settings")), {"settings.hotkeys", "project.formats", "settings.cache"});
    add(menuBar()->addMenu(tr("&Help")), {"help.github", "help.about"});

    auto bar = [this](const QString& name, std::initializer_list<QAction*> items) {
        QToolBar* tb = addToolBar(name);
        tb->setObjectName(name);
        tb->setIconSize(QSize(22, 22));
        tb->setToolButtonStyle(Qt::ToolButtonIconOnly);
        for (QAction* a : items) { if (a) tb->addAction(a); else tb->addSeparator(); }
        return tb;
    };
    bar("File", {acts_["file.open_dir"], acts_["file.open_image"], acts_["file.save"], acts_["file.export"]});
    bar("AI and data", {acts_["ai.autolabel"], acts_["data.augment"]});
    bar("Navigate", {acts_["nav.prev"], acts_["nav.next"]});
    QToolBar* tt = bar("Tools", {toolActions_[Canvas::Tool::Select], toolActions_[Canvas::Tool::Box],
                                 toolActions_[Canvas::Tool::Oriented], toolActions_[Canvas::Tool::Polygon],
                                 toolActions_[Canvas::Tool::Cuboid]});
    bar("Edit", {actUndo_, actRedo_, acts_["edit.delete"], acts_["edit.duplicate"]});
    bar("View", {acts_["view.zoom_out"], acts_["view.zoom_in"], acts_["view.fit"], nullptr, acts_["view.theme"]});
    addToolBarBreak();
    QToolBar* tb = addToolBar(tr("Task"));
    tb->setObjectName("Task");
    tb->addWidget(new QLabel(tr(" Task: ")));
    tb->addWidget(taskBox_);
    Q_UNUSED(tt);
}

void MainWindow::buildDocks() {
    taskBox_ = new QComboBox;
    taskBox_->setObjectName("taskBox");
    for (Task t : allTasks()) taskBox_->addItem(taskTitle(t), int(t));
    connect(taskBox_, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!blockSignals_) changeTask(Task(taskBox_->currentData().toInt()));
    });

    auto dock = [this](const QString& title, QWidget* w, Qt::DockWidgetArea area) {
        auto* d = new QDockWidget(title, this);
        d->setObjectName(title);
        d->setWidget(w);
        addDockWidget(area, d);
        return d;
    };
    fileList_ = new QListView;
    fileList_->setObjectName("imageList");
    thumbs_ = new ThumbnailService(56, this);
    fileModel_ = new ImageListModel(&proj_, thumbs_, this);
    fileList_->setModel(fileModel_);
    fileList_->setItemDelegate(new ImageItemDelegate(fileList_));
    fileList_->setIconSize(QSize(56, 56));
    fileList_->setUniformItemSizes(true);
    fileList_->setSpacing(1);
    fileList_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    connect(fileList_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& cur) {
        if (!blockSignals_ && cur.isValid()) loadIndex(fileModel_->imageForRow(cur.row()));
    });
    auto* iw = new QWidget;
    auto* il = new QVBoxLayout(iw);
    il->setContentsMargins(4, 4, 4, 4);
    filterBox_ = new QComboBox;
    filterBox_->setObjectName("imageFilter");
    filterBox_->addItems({tr("All images"), tr("Not labeled"), tr("Labeled"), tr("With problems (last validation)")});
    imageSummary_ = new QLabel;
    imageSummary_->setProperty("role", "muted");
    connect(filterBox_, &QComboBox::currentIndexChanged, this, [this](int i) { if (!blockSignals_) applyFilter(i); });
    il->addWidget(filterBox_);
    il->addWidget(fileList_, 1);
    il->addWidget(imageSummary_);
    dock(tr("Images"), iw, Qt::RightDockWidgetArea);

    auto* cw = new QWidget;
    auto* cl = new QVBoxLayout(cw);
    cl->setContentsMargins(4, 4, 4, 4);
    classList_ = new QListWidget;
    connect(classList_, &QListWidget::currentRowChanged, this, [this](int r) {
        if (!blockSignals_ && r >= 0) setCurrentClass(r);
    });
    auto* row = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add"));
    auto* ren = new QPushButton(tr("Rename"));
    auto* delc = new QPushButton(tr("Delete"));
    connect(add, &QPushButton::clicked, this, [this] { addClass(); });
    connect(ren, &QPushButton::clicked, this, [this] { renameClass(); });
    row->addWidget(add);
    row->addWidget(ren);
    row->addWidget(delc);
    for (const char* id : {"project.class_up", "project.class_down"}) {
        auto* tb = new QToolButton;
        tb->setDefaultAction(acts_[id]);
        tb->setAutoRaise(true);
        row->addWidget(tb);
    }
    connect(delc, &QPushButton::clicked, this, [this] { deleteClass(); });
    cl->addWidget(classList_);
    cl->addLayout(row);
    dock(tr("Classes"), cw, Qt::RightDockWidgetArea);

    annList_ = new QListWidget;
    connect(annList_, &QListWidget::currentRowChanged, this, [this](int r) { if (!blockSignals_) canvas_->select(r); });
    connect(annList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) {
        const int r = annList_->currentRow();
        if (r < 0) return;
        bool ok = false;
        const QString n = QInputDialog::getItem(this, tr("Change class"), tr("Class:"), proj_.labels.names,
                                                doc_.items[r].classId, false, &ok);
        if (ok) canvas_->setClassOfSelected(proj_.labels.names.indexOf(n));
    });
    dock(tr("Annotations"), annList_, Qt::RightDockWidgetArea);
}

void MainWindow::refreshIcons() {
    for (auto it = iconNames_.begin(); it != iconNames_.end(); ++it) it.key()->setIcon(Theme::instance().icon(it.value()));
    refreshFiles();
}

void MainWindow::refreshTools() {
    const QList<ShapeType> allowed = shapesForTask(proj_.task);
    for (auto it = toolActions_.begin(); it != toolActions_.end(); ++it) {
        if (it.key() == Canvas::Tool::Select) continue;
        it.value()->setVisible(allowed.contains(shapeOf(it.key())));
    }
    const Canvas::Tool cur = canvas_->tool();
    if (cur != Canvas::Tool::Select && !allowed.contains(shapeOf(cur))) {
        for (auto it = toolActions_.begin(); it != toolActions_.end(); ++it)
            if (it.key() != Canvas::Tool::Select && it.value()->isVisible()) { it.value()->trigger(); break; }
    }
    blockSignals_ = true;
    taskBox_->setCurrentIndex(taskBox_->findData(int(proj_.task)));
    blockSignals_ = false;
}

void MainWindow::refreshTitle() {
    QString t = "Lablee";
    if (cur_ >= 0) t = QString("%1 - Lablee [*]").arg(QFileInfo(proj_.images[cur_]).fileName());
    setWindowTitle(t);
    setWindowModified(dirty_);
}

void MainWindow::refreshFiles() {
    blockSignals_ = true;
    fileModel_->reload();
    if (cur_ >= 0) fileList_->setCurrentIndex(fileModel_->indexForImage(cur_));
    blockSignals_ = false;
    updateImageSummary();
}

void MainWindow::refreshClasses() {
    blockSignals_ = true;
    classList_->clear();
    for (int i = 0; i < proj_.labels.names.size(); ++i)
        classList_->addItem(new QListWidgetItem(swatch(proj_.labels.color(i)),
                                                (i < 9 ? QString("%1  ").arg(i + 1) : QString("    ")) + proj_.labels.names[i]));
    curClass_ = std::clamp(curClass_, 0, std::max(0, int(proj_.labels.names.size()) - 1));
    classList_->setCurrentRow(proj_.labels.names.isEmpty() ? -1 : curClass_);
    blockSignals_ = false;
    canvas_->setCurrentClass(curClass_);
    canvas_->update();
    updateClassActions();
}

void MainWindow::refreshAnnotations() {
    blockSignals_ = true;
    annList_->clear();
    for (int i = 0; i < doc_.items.size(); ++i) {
        const Annotation& a = doc_.items[i];
        annList_->addItem(new QListWidgetItem(swatch(proj_.labels.color(a.classId)),
                                              QString("%1  %2  [%3]%4").arg(i + 1).arg(proj_.labels.name(a.classId), shapeId(a.type), a.score >= 0 ? QString("  %1").arg(a.score, 0, 'f', 2) : QString())));
    }
    annList_->setCurrentRow(canvas_->selected());
    blockSignals_ = false;
    countLabel_->setText(cur_ >= 0 ? (doc_.items.size() == 1 ? tr("1 annotation") : tr("%1 annotations").arg(doc_.items.size())) : QString());
}

void MainWindow::setCurrentClass(int c) {
    if (c < 0 || c >= proj_.labels.names.size()) {
        statusBar()->showMessage(tr("No class %1 yet. Add one with N.").arg(c + 1), 3000);
        return;
    }
    curClass_ = c;
    updateClassActions();
    canvas_->setCurrentClass(c);
    blockSignals_ = true;
    classList_->setCurrentRow(c);
    blockSignals_ = false;
    if (canvas_->tool() == Canvas::Tool::Select) canvas_->setClassOfSelected(c);
    statusBar()->showMessage(tr("Class: %1").arg(proj_.labels.names[c]), 2000);
}

// ---------------------------------------------------------------- files

void MainWindow::chooseDir() {
    const QString d = QFileDialog::getExistingDirectory(this, tr("Open image directory"), QSettings().value("last/dir").toString());
    if (!d.isEmpty()) openPath(d);
}

void MainWindow::chooseImage() {
    const QString f = QFileDialog::getOpenFileName(this, tr("Open image"), QSettings().value("last/dir").toString(),
                                                   tr("Images (%1)").arg(Project::imageFilters().join(' ')));
    if (!f.isEmpty()) openPath(f);
}

void MainWindow::chooseOutDir() {
    const QString d = QFileDialog::getExistingDirectory(this, tr("Label output directory"), proj_.outDir);
    if (d.isEmpty()) return;
    saveCurrent();
    proj_.setOutDir(d);
    refreshTools();
    refreshClasses();
    refreshFiles();
    if (cur_ >= 0) loadIndex(cur_);
}

void MainWindow::openPath(const QString& path) {
    const QFileInfo fi(path);
    const QString dir = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
    if (cur_ >= 0) saveCurrent();
    if (!proj_.openDir(dir)) {
        QMessageBox::warning(this, tr("No images"), tr("No supported images found in\n%1").arg(dir));
        return;
    }
    QSettings().setValue("last/dir", dir);
    {
        const QString key = "filter/" + QString::fromLatin1(QCryptographicHash::hash(dir.toUtf8(), QCryptographicHash::Md5).toHex());
        const int saved = QSettings().value(key, 0).toInt();  // only the labeled/not labeled filters can be restored
        blockSignals_ = true;
        filterBox_->setCurrentIndex(saved == 1 || saved == 2 ? saved : 0);
        blockSignals_ = false;
        fileModel_->setFilter(ImageListModel::Filter(filterBox_->currentIndex()));
    }
    cur_ = -1;
    curClass_ = 0;
    refreshTools();
    if (canvas_->tool() == Canvas::Tool::Select) {
        for (auto it = toolActions_.begin(); it != toolActions_.end(); ++it)
            if (it.key() != Canvas::Tool::Select && it.value()->isVisible()) { it.value()->trigger(); break; }
    }
    refreshClasses();
    refreshFiles();
    loadIndex(fi.isFile() ? std::max(0, int(proj_.images.indexOf(fi.absoluteFilePath()))) : 0);
}

void MainWindow::prefetchAround(int i) {
    for (int off : {1, 2, -1}) {
        const int j = i + off;
        if (j >= 0 && j < proj_.images.size()) loader_->prefetch(proj_.images[j]);
    }
}

void MainWindow::loadIndex(int i) {
    if (i < 0 || i >= proj_.images.size()) return;
    if (cur_ >= 0 && dirty_ && !saveCurrent()) { target_ = cur_; refreshFiles(); return; }
    target_ = i;
    const int token = ++loadToken_;
    const QString path = proj_.images[i];
    prefetchAround(i);
    const QImage cached = cache_.get(path);
    if (!cached.isNull()) { applyLoaded(i, cached); return; }
    statusBar()->showMessage(tr("Loading %1...").arg(QFileInfo(path).fileName()));
    blockSignals_ = true;
    fileList_->setCurrentIndex(fileModel_->indexForImage(i));
    blockSignals_ = false;
    loader_->request(path, token);  // decoded off the UI thread; onImageLoaded() continues
}

void MainWindow::onImageLoaded(const QString& path, int token, const QImage& img, const QString& err) {
    if (token != loadToken_ || target_ < 0 || target_ >= proj_.images.size() || proj_.images[target_] != path) return;  // superseded
    if (img.isNull()) {
        QMessageBox::warning(this, tr("Cannot open image"), tr("%1\n%2").arg(path, err));
        target_ = cur_;
        refreshFiles();
        return;
    }
    applyLoaded(target_, img);
}

void MainWindow::applyLoaded(int i, const QImage& img) {
    const QString path = proj_.images[i];
    const int nBefore = proj_.labels.names.size();
    LoadInfo li;
    proj_.loadDoc(path, doc_, &li);
    doc_.size = img.size();
    cur_ = i;
    target_ = i;
    dirty_ = false;

    if (!li.externallyModified.isEmpty()) {
        const QString fmt = li.externallyModified.first();
        QMessageBox box(QMessageBox::Warning, tr("Labels changed outside Lablee"),
                        tr("The %1 label file for %2 was modified since Lablee last saved it.\n\nLablee's own copy is complete and lossless. "
                           "Importing the external file keeps only what that format can express.").arg(fmt, QFileInfo(path).fileName()), QMessageBox::NoButton, this);
        auto* keep = box.addButton(tr("Keep Lablee's version"), QMessageBox::AcceptRole);
        auto* ext = box.addButton(tr("Use the external file"), QMessageBox::DestructiveRole);
        box.setDefaultButton(keep);
        box.exec();
        if (box.clickedButton() == ext) {
            LoadInfo li2;
            proj_.loadDoc(path, doc_, &li2, fmt);
            doc_.size = img.size();
        }
        dirty_ = true;  // saving rewrites every export so the files agree again
    }
    if (li.sidecarCorrupt) { statusBar()->showMessage(tr("The Lablee sidecar was unreadable; labels were restored from the exported files and will be re-saved."), 8000); dirty_ = true; }
    if (li.imageChanged) statusBar()->showMessage(tr("This image differs from the one its labels were made on."), 8000);

    canvas_->setDoc(&doc_);
    canvas_->setImage(img);
    if (proj_.labels.names.size() != nBefore) { proj_.saveMeta(); refreshClasses(); }
    blockSignals_ = true;
    fileList_->setCurrentIndex(fileModel_->indexForImage(i));
    blockSignals_ = false;
    refreshAnnotations();
    refreshTitle();
    sizeLabel_->setText(QString("%1 x %2").arg(img.width()).arg(img.height()));
    if (!li.imageChanged && !li.sidecarCorrupt) statusBar()->showMessage(tr("%1 / %2   %3").arg(i + 1).arg(proj_.images.size()).arg(QFileInfo(path).fileName()));
    if (pendingSelect_ >= 0) {
        toolActions_[Canvas::Tool::Select]->trigger();
        if (pendingSelect_ < doc_.items.size()) canvas_->select(pendingSelect_);
        pendingSelect_ = -1;
    }
}

bool MainWindow::saveCurrent() {
    if (cur_ < 0) return true;
    QString err;
    SaveStatus st = proj_.saveDocChecked(doc_, &err, false);
    if (st == SaveStatus::Conflict) {
        QMessageBox box(QMessageBox::Warning, tr("Labels were saved elsewhere"),
                        err + tr("\n\nOverwrite them with what you see here, or reload them and discard your changes to this image?"), QMessageBox::NoButton, this);
        auto* over = box.addButton(tr("Overwrite"), QMessageBox::DestructiveRole);
        auto* reload = box.addButton(tr("Reload their version"), QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == over) st = proj_.saveDocChecked(doc_, &err, true);
        else if (box.clickedButton() == reload) { dirty_ = false; loadIndex(cur_); return true; }
        else return false;
    }
    if (st != SaveStatus::Ok) {
        QMessageBox::warning(this, tr("Save failed"), err);
        return false;
    }
    dirty_ = false;
    fileModel_->imageChanged(cur_);
    refreshTitle();
    statusBar()->showMessage(tr("Saved to %1").arg(proj_.outDir), 2500);
    return true;
}

// ---------------------------------------------------------------- project actions

void MainWindow::changeTask(Task t) {
    if (t == proj_.task) return;
    if (cur_ >= 0) saveCurrent();
    proj_.setTask(t);
    proj_.saveMeta();
    refreshTools();
    refreshFiles();
    if (cur_ >= 0) loadIndex(cur_);
}

void MainWindow::addClass() {
    bool ok = false;
    const QString n = QInputDialog::getText(this, tr("Add class"), tr("Class name:"), QLineEdit::Normal, {}, &ok).trimmed();
    if (!ok || n.isEmpty()) return;
    if (proj_.labels.names.contains(n)) { setCurrentClass(proj_.labels.names.indexOf(n)); return; }
    proj_.labels.names << n;
    proj_.saveMeta();
    curClass_ = proj_.labels.names.size() - 1;
    refreshClasses();
    refreshAnnotations();
}

void MainWindow::renameClass() {
    if (curClass_ < 0 || curClass_ >= proj_.labels.names.size()) return;
    bool ok = false;
    const QString n = QInputDialog::getText(this, tr("Rename class"), tr("Class name:"), QLineEdit::Normal,
                                            proj_.labels.names[curClass_], &ok).trimmed();
    if (!ok || n.isEmpty()) return;
    proj_.labels.names[curClass_] = n;
    proj_.saveMeta();
    refreshClasses();
    refreshAnnotations();
    if (cur_ >= 0) { dirty_ = true; refreshTitle(); }  // label files written by name (VOC, DOTA) must be rewritten
}

void MainWindow::importClasses() {
    const QString f = QFileDialog::getOpenFileName(this, tr("Import classes"), proj_.imageDir, tr("Text (*.txt)"));
    if (f.isEmpty()) return;
    QFile file(f);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    while (!file.atEnd()) {
        const QString n = QString::fromUtf8(file.readLine()).trimmed();
        if (!n.isEmpty() && !proj_.labels.names.contains(n)) proj_.labels.names << n;
    }
    proj_.saveMeta();
    refreshClasses();
}

void MainWindow::editFormats() {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Output formats"));
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(new QLabel(tr("Formats written on every save for task: <b>%1</b>").arg(taskTitle(proj_.task))));
    QList<QCheckBox*> boxes;
    for (const FormatInfo& f : formatsForTask(proj_.task)) {
        if (!f.perImage || f.id == "lablee") continue;
        auto* cb = new QCheckBox(f.name);
        cb->setChecked(proj_.formats.contains(f.id));
        cb->setProperty("fmt", f.id);
        boxes << cb;
        lay->addWidget(cb);
    }
    auto* side = new QCheckBox(tr("Also keep a lossless Lablee sidecar in .lablee/ (recommended)"));
    side->setChecked(proj_.sidecar);
    lay->addWidget(side);
    lay->addWidget(new QLabel(tr("Output directory: %1\nEach format is written to its own subfolder, for example labels/yolo/.").arg(proj_.outDir)));
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(bb);
    if (dlg.exec() != QDialog::Accepted) return;
    QStringList sel;
    for (QCheckBox* cb : boxes) if (cb->isChecked()) sel << cb->property("fmt").toString();
    proj_.formats = sel.isEmpty() ? defaultFormats(proj_.task) : sel;
    proj_.sidecar = side->isChecked() || sel.isEmpty();
    proj_.saveMeta();
    if (cur_ >= 0) { dirty_ = true; saveCurrent(); }
    refreshFiles();
}

void MainWindow::exportDataset() {
    if (proj_.images.isEmpty()) return;
    saveCurrent();
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Export dataset"));
    auto* form = new QFormLayout(&dlg);
    auto* fmt = new QComboBox;
    for (const FormatInfo& f : formatsForTask(proj_.task))
        if (f.id != "lablee") fmt->addItem(f.name, f.id);
    const int def = fmt->findData(proj_.formats.value(0));
    if (def >= 0) fmt->setCurrentIndex(def);
    auto* path = new QLineEdit(proj_.imageDir + "/dataset");
    auto* browse = new QPushButton(tr("Browse..."));
    auto* prow = new QHBoxLayout;
    prow->addWidget(path);
    prow->addWidget(browse);
    connect(browse, &QPushButton::clicked, &dlg, [&] {
        const QString d = QFileDialog::getExistingDirectory(&dlg, tr("Export to"), path->text());
        if (!d.isEmpty()) path->setText(d);
    });
    auto spin = [](double v) { auto* s = new QDoubleSpinBox; s->setRange(0, 100); s->setDecimals(0); s->setSuffix(" %"); s->setValue(v); return s; };
    QDoubleSpinBox *tr_ = spin(80), *va = spin(10), *te = spin(10);
    auto* seed = new QSpinBox;
    seed->setRange(0, 999999);
    auto* copy = new QCheckBox(tr("Copy images into the dataset"));
    copy->setChecked(true);
    auto* unl = new QCheckBox(tr("Include images without annotations"));
    form->addRow(tr("Format"), fmt);
    form->addRow(tr("Output"), prow);
    form->addRow(tr("Train"), tr_);
    form->addRow(tr("Validation"), va);
    form->addRow(tr("Test"), te);
    form->addRow(tr("Shuffle seed"), seed);
    form->addRow(copy);
    form->addRow(unl);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(bb);
    if (dlg.exec() != QDialog::Accepted) return;

    const double sum = tr_->value() + va->value() + te->value();
    if (sum <= 0) return;
    Project::ExportOptions o;
    o.format = fmt->currentData().toString();
    o.outDir = path->text();
    o.train = tr_->value() / sum;
    o.val = va->value() / sum;
    o.test = te->value() / sum;
    o.seed = seed->value();
    o.copyImages = copy->isChecked();
    o.includeUnlabeled = unl->isChecked();

    auto snap = std::make_shared<Project>(proj_);
    QString err;
    const JobOutcome outcome = runJob(this, tr("Exporting dataset..."), [snap, o](const JobRunner::Progress& progress, QString* e) { return snap->exportDataset(o, e, progress); }, &err);
    if (outcome == JobOutcome::Cancelled) return;
    const bool ok = outcome == JobOutcome::Ok;
    if (ok) QMessageBox::information(this, tr("Export finished"), tr("Dataset written to\n%1").arg(o.outDir));
    else QMessageBox::warning(this, tr("Export failed"), err);
}

void MainWindow::manageModels() {
    ModelsDialog dlg(cur_ >= 0 ? proj_.images[cur_] : QString(), proj_.labels, this);
    dlg.exec();
}

void MainWindow::autoLabel() {
    if (proj_.images.isEmpty()) { statusBar()->showMessage(tr("Open a directory first"), 3000); return; }
    saveCurrent();
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Auto-label with teacher model"));
    auto* form = new QFormLayout(&dlg);
    auto* prof = new QComboBox;
    QList<ModelProfile> profiles;
    auto fill = [&] {
        profiles = ModelProfile::loadAll();
        prof->clear();
        for (const ModelProfile& p : profiles) prof->addItem(p.name);
    };
    fill();
    auto* manage = new QPushButton(tr("Manage models..."));
    auto* prow = new QHBoxLayout;
    prow->addWidget(prof, 1);
    prow->addWidget(manage);
    auto* scope = new QComboBox;
    scope->addItem(tr("Current image"));
    scope->addItem(tr("All unlabeled images"));
    scope->addItem(tr("All images"));
    scope->setCurrentIndex(1);
    auto* mode = new QComboBox;
    mode->addItem(tr("Add to existing annotations"));
    mode->addItem(tr("Replace existing annotations"));
    auto* conf = new QDoubleSpinBox;
    conf->setRange(0, 1); conf->setSingleStep(0.05); conf->setDecimals(2); conf->setValue(0.25);
    auto* addNew = new QCheckBox(tr("Create classes the model reports that the project does not have yet"));
    addNew->setChecked(true);
    auto* note = new QLabel(tr("Predictions are saved with their confidence and drawn with it, so you can review and correct them before training a student."));
    note->setWordWrap(true);
    form->addRow(tr("Model"), prow);
    form->addRow(tr("Images"), scope);
    form->addRow(tr("Existing labels"), mode);
    form->addRow(tr("Min confidence"), conf);
    form->addRow(addNew);
    form->addRow(note);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(prof, &QComboBox::currentIndexChanged, &dlg, [&](int i) { if (i >= 0 && i < profiles.size()) conf->setValue(profiles[i].confidence); });
    connect(manage, &QPushButton::clicked, &dlg, [&] {
        ModelsDialog md(cur_ >= 0 ? proj_.images[cur_] : QString(), proj_.labels, &dlg);
        md.exec();
        fill();
    });
    if (!profiles.isEmpty()) conf->setValue(profiles[0].confidence);
    if (dlg.exec() != QDialog::Accepted) return;
    if (prof->currentIndex() < 0) { QMessageBox::information(this, tr("No model"), tr("Create a teacher model first (Tools > Teacher models).")); return; }

    ModelProfile profile = profiles[prof->currentIndex()];
    profile.confidence = conf->value();
    QList<int> idx;
    for (int i = 0; i < proj_.images.size(); ++i) {
        if (scope->currentIndex() == 0 && i != cur_) continue;
        if (scope->currentIndex() == 1 && proj_.hasLabels(proj_.images[i])) continue;
        idx << i;
    }
    if (idx.isEmpty()) { QMessageBox::information(this, tr("Nothing to do"), tr("No images match.")); return; }

    QProgressDialog prog(tr("Running teacher model..."), tr("Cancel"), 0, idx.size(), this);
    prog.setWindowModality(Qt::WindowModal);
    int done = 0, failed = 0, objects = 0;
    QString firstErr;
    for (int i : idx) {
        prog.setValue(done);
        prog.setLabelText(tr("%1 (%2 of %3)").arg(QFileInfo(proj_.images[i]).fileName()).arg(done + 1).arg(idx.size()));
        if (prog.wasCanceled()) break;
        const ModelResult r = ModelRunner::predict(profile, proj_.images[i], proj_.labels, addNew->isChecked(), [&] { return prog.wasCanceled(); });
        ++done;
        if (!r.ok) { ++failed; if (firstErr.isEmpty()) firstErr = r.error; if (r.error == "Cancelled") break; continue; }
        ImageDoc d;
        if (!proj_.loadDoc(proj_.images[i], d)) { ++failed; continue; }
        if (mode->currentIndex() == 1) d.items.clear();
        d.items += r.items;
        objects += r.items.size();
        QString err;
        if (!proj_.saveDoc(d, &err)) { ++failed; if (firstErr.isEmpty()) firstErr = err; }
    }
    prog.setValue(idx.size());
    proj_.saveMeta();
    refreshClasses();
    refreshFiles();
    if (cur_ >= 0) loadIndex(cur_);
    QString msg = tr("%1 images processed, %2 objects added.").arg(done - failed).arg(objects);
    if (failed) msg += tr("\n%1 failed. First error:\n%2").arg(failed).arg(firstErr);
    QMessageBox::information(this, tr("Auto-label finished"), msg);
}

void MainWindow::augmentDialog() {
    if (proj_.images.isEmpty()) return;
    saveCurrent();
    AugmentDialog dlg(proj_, cur_ >= 0 ? proj_.images[cur_] : QString(), this);
    dlg.exec();
}

void MainWindow::importCoco() {
    if (proj_.images.isEmpty()) { statusBar()->showMessage(tr("Open a directory first"), 3000); return; }
    const QString f = QFileDialog::getOpenFileName(this, tr("Import COCO annotations"), proj_.imageDir, tr("COCO JSON (*.json)"));
    if (f.isEmpty()) return;
    QMessageBox box(QMessageBox::Question, tr("Import COCO"), tr("Merge with existing annotations or replace them for the images in this file?"), QMessageBox::NoButton, this);
    auto* merge = box.addButton(tr("Merge"), QMessageBox::AcceptRole);
    auto* repl = box.addButton(tr("Replace"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != merge && box.clickedButton() != repl) return;
    saveCurrent();
    QString err;
    auto snap = std::make_shared<Project>(proj_);
    auto matched = std::make_shared<int>(0);
    const bool replace = box.clickedButton() == repl;
    const JobOutcome outcome = runJob(this, tr("Importing COCO annotations..."), [snap, matched, f, replace](const JobRunner::Progress& progress, QString* e) {
        *matched = snap->importCoco(f, replace, e, progress);
        return *matched >= 0;
    }, &err);
    if (outcome == JobOutcome::Failed) { QMessageBox::warning(this, tr("Import failed"), err); return; }
    proj_.labels = snap->labels;
    const int n = *matched;
    refreshClasses();
    refreshFiles();
    if (cur_ >= 0) loadIndex(cur_);
    QMessageBox::information(this, tr("Import finished"), tr("Annotations imported for %1 images (matched by file name).").arg(n));
}

void MainWindow::deleteClass() {
    if (curClass_ < 0 || curClass_ >= proj_.labels.names.size()) return;
    saveCurrent();
    const int from = curClass_;
    const Project::Usage u = proj_.classUsage(from);
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Delete class \"%1\"").arg(proj_.labels.names[from]));
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(new QLabel(tr("Used by %1 annotations in %2 images. Class ids above it shift down by one in every label file.").arg(u.annotations).arg(u.images)));
    auto* del = new QRadioButton(tr("Delete the class and its annotations"));
    auto* mrg = new QRadioButton(tr("Merge its annotations into:"));
    auto* target = new QComboBox;
    for (int i = 0; i < proj_.labels.names.size(); ++i) if (i != from) target->addItem(proj_.labels.names[i], i);
    del->setChecked(true);
    mrg->setEnabled(target->count() > 0);
    auto* mrow = new QHBoxLayout;
    mrow->addWidget(mrg);
    mrow->addWidget(target, 1);
    lay->addWidget(del);
    lay->addLayout(mrow);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    QString err;
    const int to = mrg->isChecked() ? target->currentData().toInt() : -1;
    auto snap = std::make_shared<Project>(proj_);
    const JobOutcome outcome = runJob(this, tr("Renumbering label files..."), [snap, from, to](const JobRunner::Progress& progress, QString* e) { return snap->removeClass(from, to, e, progress); }, &err);
    if (outcome == JobOutcome::Cancelled) return;
    if (outcome != JobOutcome::Ok) { QMessageBox::warning(this, tr("Cannot delete class"), err); return; }
    proj_.labels = snap->labels;
    curClass_ = std::max(0, from - 1);
    refreshClasses();
    refreshFiles();
    if (cur_ >= 0) loadIndex(cur_);
}

void MainWindow::stepImage(int dir) {
    const int base = target_ >= 0 ? target_ : cur_;
    const int next = fileModel_->step(base < 0 ? (dir > 0 ? -1 : int(proj_.images.size())) : base, dir);
    if (next >= 0) loadIndex(next);
    else statusBar()->showMessage(dir > 0 ? tr("No further image in this list") : tr("No earlier image in this list"), 2500);
}

void MainWindow::applyFilter(int index) {
    if (index == 3 && !fileModel_->hasProblemData()) {
        statusBar()->showMessage(tr("Run Tools > Validate dataset first; its findings drive this filter."), 6000);
        blockSignals_ = true;
        filterBox_->setCurrentIndex(0);
        blockSignals_ = false;
        index = 0;
    }
    fileModel_->setFilter(ImageListModel::Filter(index));
    const QString dir = proj_.imageDir;
    if (!dir.isEmpty())
        QSettings().setValue("filter/" + QString::fromLatin1(QCryptographicHash::hash(dir.toUtf8(), QCryptographicHash::Md5).toHex()), index);
    blockSignals_ = true;
    fileList_->setCurrentIndex(fileModel_->indexForImage(cur_));
    blockSignals_ = false;
    updateImageSummary();
}

void MainWindow::updateImageSummary() {
    const int total = fileModel_->totalCount(), shown = fileModel_->visibleCount();
    imageSummary_->setText(fileModel_->filter() == ImageListModel::Filter::All ? tr("%1 images").arg(total) : tr("%1 of %2 images").arg(shown).arg(total));
}

void MainWindow::updateClassActions() {
    const int n = int(proj_.labels.names.size());
    acts_["project.class_up"]->setEnabled(curClass_ > 0 && curClass_ < n);
    acts_["project.class_down"]->setEnabled(curClass_ >= 0 && curClass_ < n - 1);
}

void MainWindow::moveCurrentClass(int delta) {
    const int from = curClass_, to = from + delta;
    if (from < 0 || to < 0 || to >= proj_.labels.names.size()) return;
    saveCurrent();
    auto snap = std::make_shared<Project>(proj_);
    QString err;
    const JobOutcome outcome = runJob(this, tr("Renumbering label files..."), [snap, from, to](const JobRunner::Progress& progress, QString* e) { return snap->moveClass(from, to, e, progress); }, &err);
    if (outcome == JobOutcome::Cancelled) return;
    if (outcome != JobOutcome::Ok) { QMessageBox::warning(this, tr("Cannot move class"), err); return; }
    proj_.labels = snap->labels;
    curClass_ = to;
    refreshClasses();
    refreshFiles();
    if (cur_ >= 0) loadIndex(cur_);  // the open image carries the old ids
}

void MainWindow::setCacheSize() {
    bool ok = false;
    const int mb = QInputDialog::getInt(this, tr("Image cache"), tr("Memory for decoded images in MB. Larger values make moving between big images instant:"),
                                        int(cache_.budget() / (1024 * 1024)), 64, 32768, 64, &ok);
    if (!ok) return;
    cache_.setBudget(qint64(mb) * 1024 * 1024);
    QSettings().setValue("cache/mb", mb);
}

void MainWindow::openValidate() {
    if (proj_.images.isEmpty()) { statusBar()->showMessage(tr("Open a directory first"), 3000); return; }
    saveCurrent();
    if (!validateDlg_) {
        validateDlg_ = new ValidateDialog(proj_, this);
        validateDlg_->setAttribute(Qt::WA_DeleteOnClose);
        connect(validateDlg_, &ValidateDialog::jumpTo, this, [this](const QString& path, int ann) {
            const int row = int(proj_.images.indexOf(path));
            if (row < 0) return;
            pendingSelect_ = ann;
            loadIndex(row);
        });
        connect(validateDlg_, &ValidateDialog::problemImages, this, [this](const QStringList& list) { fileModel_->setProblemImages(QSet<QString>(list.begin(), list.end())); });
        connect(validateDlg_, &ValidateDialog::aboutToFix, this, [this] { saveCurrent(); });
        connect(validateDlg_, &ValidateDialog::labelsModified, this, [this] { dirty_ = false; refreshFiles(); if (cur_ >= 0) loadIndex(cur_); });
    }
    validateDlg_->show();
    validateDlg_->raise();
    validateDlg_->activateWindow();
}

void MainWindow::about() {
    QMessageBox::about(this, tr("About Lablee"),
        tr("<h3>Lablee %1</h3><p>Image annotation for object detection, 3D cuboids, oriented boxes "
           "and instance segmentation.</p><p>Built with Qt %2.</p>"
           "<p><a href=\"https://github.com/eulercodes/Lablee\">github.com/eulercodes/Lablee</a></p>")
            .arg(QApplication::applicationVersion(), QString::fromLatin1(qVersion())));
}

// ---------------------------------------------------------------- events

void MainWindow::closeEvent(QCloseEvent* e) {
    if (!saveCurrent()) { e->ignore(); return; }
    QSettings s;
    s.setValue("window/geometry", saveGeometry());
    s.setValue("window/state", saveState());
    e->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* e) {
    for (const QUrl& u : e->mimeData()->urls())
        if (u.isLocalFile()) { openPath(u.toLocalFile()); break; }
}

}  // namespace lablee
