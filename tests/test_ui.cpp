// Headless GUI smoke test: draws every shape type with simulated mouse input,
// saves, checks the label files, rebinds a hotkey, and writes theme screenshots.
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QPushButton>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>

#include "core/Project.h"
#include "ui/Canvas.h"
#include "ui/AugmentDialog.h"
#include "ui/Hotkeys.h"
#include "ui/ModelsDialog.h"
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
    auto* taskBox = w.findChild<QComboBox*>();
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
