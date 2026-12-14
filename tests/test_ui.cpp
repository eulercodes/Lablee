// Headless GUI smoke test: draws every shape type with simulated mouse input,
// saves, checks the label files, rebinds a hotkey, and writes theme screenshots.
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QPushButton>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QListView>
#include <QTreeWidget>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>

#include "core/Project.h"
#include "ui/Canvas.h"
#include "ui/AugmentDialog.h"
#include "ui/Hotkeys.h"
#include "ui/ModelsDialog.h"
#include "ui/ValidateDialog.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

using namespace lablee;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static int lineCount(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return -1;
    return QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts).size();
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    QTemporaryDir cfg, data;
    qputenv("XDG_CONFIG_HOME", cfg.path().toUtf8());
    QApplication app(argc, argv);
    QApplication::setOrganizationName("LableeTest");
    QApplication::setApplicationName("LableeTest");
    Theme::instance().init();

    QImage img(800, 600, QImage::Format_RGB32);
    img.fill(QColor("#8aa0b0"));
    QPainter p(&img);
    p.setBrush(QColor("#c06040")); p.drawRect(150, 150, 200, 120);
    p.setBrush(QColor("#40a070")); p.drawEllipse(450, 250, 220, 200);
    p.end();
    img.save(data.path() + "/a.png");
    img.save(data.path() + "/b.png");
    QDir().mkpath(data.path() + "/labels");
    QFile cls(data.path() + "/labels/classes.txt");
    cls.open(QIODevice::WriteOnly);
    cls.write("car\nperson\n");
    cls.close();

    MainWindow w;
    w.resize(1280, 800);
    w.show();
    QTest::qWait(50);
    if (!qEnvironmentVariable("LABLEE_SHOT_DIR").isEmpty()) w.grab().save(qEnvironmentVariable("LABLEE_SHOT_DIR") + "/empty.png");
    w.openPath(data.path());
    std::printf("stage opened\n");
    Canvas* c = w.findChild<Canvas*>();
    for (int i = 0; i < 200 && !(c && c->hasImage()); ++i) QTest::qWait(25);  // images load on a worker thread
    CHECK(c && c->hasImage());
    auto* taskBox = w.findChild<QComboBox*>("taskBox");
    CHECK(c && taskBox);
    QTest::qWait(50);

    const QPoint ctr = c->rect().center();
    c->setTool(Canvas::Tool::Box);
    QTest::mouseMove(c, ctr + QPoint(60, 40));
    QTest::qWait(30);
    if (!qEnvironmentVariable("LABLEE_SHOT_DIR").isEmpty()) w.grab().save(qEnvironmentVariable("LABLEE_SHOT_DIR") + "/crosshair.png");
    auto click = [&](QPoint pt) { QTest::mouseClick(c, Qt::LeftButton, Qt::NoModifier, pt); };
    auto drag = [&](QPoint a, QPoint b) {
        QTest::mousePress(c, Qt::LeftButton, Qt::NoModifier, a);
        QTest::mouseMove(c, (a + b) / 2);
        QTest::mouseMove(c, b);
        QTest::mouseRelease(c, Qt::LeftButton, Qt::NoModifier, b);
    };
    auto action = [&](const QString& id) {
        for (const auto& e : HotkeyManager::instance().entries()) if (e.id == id) { e.action->trigger(); return true; }
        return false;
    };
    Project probe;
    probe.openDir(data.path());
    probe.setTask(Task::Detect);
    const QString a = data.path() + "/a.png";

    std::printf("stage detect\n");
    // Detect: one box
    c->setTool(Canvas::Tool::Box);
    drag(ctr + QPoint(-200, -100), ctr + QPoint(-40, 20));
    CHECK(action("file.save"));
    CHECK(lineCount(probe.labelPath("yolo", a)) == 1);

    std::printf("stage oriented\n");
    // Oriented: three clicks
    taskBox->setCurrentIndex(taskBox->findData(int(Task::Oriented)));
    c->setTool(Canvas::Tool::Oriented);
    click(ctr + QPoint(50, -80));
    click(ctr + QPoint(200, -50));
    click(ctr + QPoint(190, 20));
    action("file.save");
    probe.setTask(Task::Oriented);
    CHECK(lineCount(probe.labelPath("yolo-obb", a)) == 2);  // the earlier box is exported as an axis-aligned OBB

    std::printf("stage segment\n");
    // Segment: polygon with 4 vertices, closed via Return action
    taskBox->setCurrentIndex(taskBox->findData(int(Task::Segment)));
    c->setTool(Canvas::Tool::Polygon);
    click(ctr + QPoint(-150, 100));
    click(ctr + QPoint(-60, 90));
    click(ctr + QPoint(-40, 180));
    click(ctr + QPoint(-140, 200));
    action("edit.finish");
    action("file.save");
    probe.setTask(Task::Segment);
    CHECK(lineCount(probe.labelPath("yolo-seg", a)) == 3);  // box + obb + polygon as polygons

    std::printf("stage cuboid\n");
    // 3D: drag front face, click depth
    taskBox->setCurrentIndex(taskBox->findData(int(Task::Detect3D)));
    c->setTool(Canvas::Tool::Cuboid);
    drag(ctr + QPoint(60, 60), ctr + QPoint(160, 150));
    click(ctr + QPoint(200, 20));
    action("file.save");
    probe.setTask(Task::Detect3D);
    CHECK(lineCount(probe.labelPath("yolo-cuboid", a)) == 1);

    std::printf("stage select\n");
    // Select, move and delete the cuboid; undo restores it.
    c->setTool(Canvas::Tool::Select);
    click(ctr + QPoint(110, 100));
    CHECK(c->selected() >= 0);
    drag(ctr + QPoint(110, 100), ctr + QPoint(130, 110));
    action("edit.delete");
    action("edit.undo");
    action("file.save");
    CHECK(lineCount(probe.labelPath("yolo-cuboid", a)) == 1);

    // Everything survives a reload through the lossless sidecar.
    Project reload;
    reload.openDir(data.path());
    ImageDoc doc;
    reload.loadDoc(a, doc);
    CHECK(doc.items.size() == 4);


    std::printf("stage dialogs\n");

    // Async navigation: next/previous load on a worker thread and the file list is virtual.
    {
        auto* list = w.findChild<QListView*>("imageList");
        CHECK(list && list->model()->rowCount() == 2);
        action("nav.next");
        for (int i = 0; i < 200 && !w.windowTitle().contains("b.png"); ++i) QTest::qWait(25);
        CHECK(w.windowTitle().contains("b.png"));
        action("nav.prev");
        for (int i = 0; i < 200 && !w.windowTitle().contains("a.png"); ++i) QTest::qWait(25);
        CHECK(w.windowTitle().contains("a.png"));
    }


    // Image list: status bar count, filter, and navigation that follows the filter.
    {
        bool countShown = false;
        for (QLabel* l : w.findChildren<QLabel*>()) countShown |= l->text().contains("annotations") && l->isVisible();
        CHECK(countShown);
        auto* filter = w.findChild<QComboBox*>("imageFilter");
        auto* list = w.findChild<QListView*>("imageList");
        CHECK(filter && list);
        if (filter && list) {
            filter->setCurrentIndex(1);  // not labeled: only b.png has no labels
            CHECK(list->model()->rowCount() == 1);
            action("nav.next");
            for (int i = 0; i < 200 && !w.windowTitle().contains("b.png"); ++i) QTest::qWait(25);
            CHECK(w.windowTitle().contains("b.png"));
            action("nav.next");  // nothing further in this list: stays on b.png
            QTest::qWait(60);
            CHECK(w.windowTitle().contains("b.png"));
            filter->setCurrentIndex(0);
            CHECK(list->model()->rowCount() == 2);
            action("nav.prev");
            for (int i = 0; i < 200 && !w.windowTitle().contains("a.png"); ++i) QTest::qWait(25);
            CHECK(w.windowTitle().contains("a.png"));
        }
    }

    // Reordering classes renumbers the labels on disk (car, person -> person, car).
    {
        action("project.class_down");
        Project check;
        check.openDir(data.path());
        CHECK(check.labels.names == QStringList({"person", "car"}));
        QFile cls(data.path() + "/labels/classes.txt");
        cls.open(QIODevice::ReadOnly);
        CHECK(cls.readAll() == "person\ncar\n");
        action("project.class_up");  // and back
        Project back;
        back.openDir(data.path());
        CHECK(back.labels.names == QStringList({"car", "person"}));
    }

    // Validation dialog runs its job in the background and lists findings.
    {
        Project pr;
        pr.openDir(data.path());
        pr.setTask(Task::DetectSegment);
        QDir().mkpath(pr.outDir + "/yolo");
        QFile ghost(pr.outDir + "/yolo/ghost.txt");
        ghost.open(QIODevice::WriteOnly);
        ghost.write("0 0.5 0.5 0.2 0.2\n");
        ghost.close();
        ValidateDialog vd(pr);
        vd.show();
        QPushButton* run = nullptr;
        for (QPushButton* b : vd.findChildren<QPushButton*>()) if (b->text() == "Validate project") run = b;
        CHECK(run);
        if (run) run->click();
        auto* tree = vd.findChild<QTreeWidget*>();
        CHECK(tree && tree->topLevelItemCount() >= 1);
        bool orphan = false;
        for (int i = 0; tree && i < tree->topLevelItemCount(); ++i) orphan |= tree->topLevelItem(i)->text(1) == "pair-orphan-label";
        CHECK(orphan);
        const QString out = qEnvironmentVariable("LABLEE_SHOT_DIR");
        if (!out.isEmpty()) vd.grab().save(out + "/validate.png");
        QFile::remove(pr.outDir + "/yolo/ghost.txt");
    }

    // New dialogs open, and the augmentation preview renders.
    {
        Project pr;
        pr.openDir(data.path());
        AugmentDialog ad(pr, a);
        ad.show();
        QPushButton* pv = nullptr;
        for (QPushButton* b : ad.findChildren<QPushButton*>()) if (b->text().startsWith("Preview")) pv = b;
        CHECK(pv);
        if (pv) pv->click();
        QLabel* view = nullptr;
        for (QLabel* l : ad.findChildren<QLabel*>()) if (!l->pixmap().isNull()) view = l;
        CHECK(view != nullptr);
        const QString out = qEnvironmentVariable("LABLEE_SHOT_DIR");
        if (!out.isEmpty()) ad.grab().save(out + "/augment.png");
        ModelsDialog md(a, pr.labels);
        md.show();
        if (!out.isEmpty()) md.grab().save(out + "/models.png");
        for (const char* id : {"ai.autolabel", "ai.models", "data.augment", "file.import_coco", "help.github"}) {
            bool found = false;
            for (const auto& e : HotkeyManager::instance().entries()) found |= e.id == id;
            CHECK(found);
        }
    }


    // Drawing with no classes defined must not create a shape with a phantom class.
    {
        LabelSet none;
        ImageDoc empty;
        empty.size = QSize(400, 300);
        QImage plain(400, 300, QImage::Format_RGB32);
        plain.fill(Qt::gray);
        Canvas cv;
        cv.resize(600, 500);
        cv.setLabels(&none);
        cv.setImage(plain);
        cv.setDoc(&empty);
        cv.show();
        int asked = 0;
        QObject::connect(&cv, &Canvas::classRequired, [&] { ++asked; });
        cv.setTool(Canvas::Tool::Box);
        QTest::mousePress(&cv, Qt::LeftButton, Qt::NoModifier, QPoint(150, 150));
        QTest::mouseMove(&cv, QPoint(260, 240));
        QTest::mouseRelease(&cv, Qt::LeftButton, Qt::NoModifier, QPoint(260, 240));
        CHECK(asked == 1 && empty.items.isEmpty());
        none.names << "thing";
        QTest::mousePress(&cv, Qt::LeftButton, Qt::NoModifier, QPoint(150, 150));
        QTest::mouseMove(&cv, QPoint(260, 240));
        QTest::mouseRelease(&cv, Qt::LeftButton, Qt::NoModifier, QPoint(260, 240));
        CHECK(empty.items.size() == 1 && empty.items[0].classId == 0);
        // the empty state offers a button, and it disappears once an image is shown
        Canvas blank;
        blank.resize(600, 500);
        blank.show();
        QPushButton* open = blank.findChild<QPushButton*>();
        CHECK(open && open->isVisible());
        int requested = 0;
        QObject::connect(&blank, &Canvas::openFolderRequested, [&] { ++requested; });
        if (open) open->click();
        CHECK(requested == 1);
        blank.setImage(plain);
        CHECK(open && !open->isVisible());
    }

    // Hotkey rebinding and conflict detection
    HotkeyManager& hm = HotkeyManager::instance();
    hm.set("tool.box", QKeySequence("B"));
    CHECK(hm.current("tool.box") == QKeySequence("B"));
    CHECK(hm.conflictWith(QKeySequence("D"), "tool.box") == "nav.next");
    hm.reset("tool.box");
    CHECK(hm.current("tool.box") == QKeySequence("W"));

    // Themes
    taskBox->setCurrentIndex(taskBox->findData(int(Task::DetectSegment)));
    for (auto m : {Theme::Light, Theme::Dark}) {
        Theme::instance().setMode(m);
        CHECK(Theme::instance().isDark() == (m == Theme::Dark));
        QTest::qWait(30);
        const QString out = qEnvironmentVariable("LABLEE_SHOT_DIR");
        if (!out.isEmpty()) w.grab().save(out + (m == Theme::Dark ? "/dark.png" : "/light.png"));
    }
    w.close();
    std::printf(failures ? "UI smoke test FAILED\n" : "UI smoke test ok\n");
    return failures ? 1 : 0;
}
