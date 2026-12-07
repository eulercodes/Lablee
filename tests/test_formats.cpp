// Round-trip every per-image format and sanity check COCO / dataset export.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <cstdio>

#include "core/Project.h"
#include "formats/Formats.h"

using namespace lablee;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static int lineCount(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return -1;
    return QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts).size();
}

static bool nearPt(const QPointF& a, const QPointF& b, double tol = 0.01) {
    return std::abs(a.x() - b.x()) < tol && std::abs(a.y() - b.y()) < tol;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    CHECK(tmp.isValid());

    LabelSet ls;
    ls.names = {"car", "person"};
    ImageDoc d;
    d.path = tmp.path() + "/img.png";
    d.size = QSize(640, 480);

    // Box
    auto box = Annotation::box(0, QRectF(10, 20, 100, 50));
    // Oriented
    auto obb = Annotation::oriented(1, {QPointF(300, 200), 120, 40, 0.5});
    // Polygon
    auto poly = Annotation::polygon(1, {QPointF(50, 50), QPointF(200, 60), QPointF(180, 220), QPointF(40, 200)});
    // Cuboid
    QVector<QPointF> c8 = {{100, 100}, {200, 100}, {200, 180}, {100, 180}, {130, 70}, {230, 70}, {230, 150}, {130, 150}};
    auto cub = Annotation::cuboid(0, c8);

    struct Case { QString fmt; QVector<Annotation> items; };
    const QVector<Case> cases = {
        {"yolo", {box}},
        {"yolo-seg", {poly}},
        {"yolo-obb", {obb}},
        {"yolo-cuboid", {cub}},
        {"voc", {box, obb, poly, cub}},
        {"dota", {obb}},
        {"lablee", {box, obb, poly, cub}},
    };
    for (const Case& c : cases) {
        ImageDoc in = d;
        in.items = c.items;
        const QString file = tmp.path() + "/out_" + c.fmt + "." + formatInfo(c.fmt)->ext;
        QString err;
        CHECK(writeLabels(c.fmt, file, in, ls, &err));
        ImageDoc out;
        out.size = d.size;
        LabelSet ls2 = ls;
        CHECK(readLabels(c.fmt, file, out, ls2, &err));
        CHECK(out.items.size() == in.items.size());
        for (int i = 0; i < std::min(out.items.size(), in.items.size()); ++i) {
            const Annotation& a = in.items[i];
            const Annotation& b = out.items[i];
            CHECK(a.classId == b.classId);
            CHECK(a.type == b.type);
            CHECK(a.pts.size() == b.pts.size());
            for (int k = 0; k < std::min(a.pts.size(), b.pts.size()); ++k) {
                const double tol = (c.fmt == "voc" && a.type == ShapeType::Box) ? 0.6 : 0.01;
                CHECK(nearPt(a.pts[k], b.pts[k], tol));
            }
        }
        std::printf("%-12s roundtrip %s\n", c.fmt.toUtf8().constData(), failures ? "(failures so far)" : "ok");
    }


    // COCO export -> import keeps every shape type distinct.
    {
        ImageDoc in = d;
        in.items = {box, obb, poly, cub};
        const QString file = tmp.path() + "/coco_rt.json";
        CHECK(writeCoco(file, {in}, ls));
        QVector<ImageDoc> back;
        LabelSet ls2;
        QString err;
        CHECK(readCoco(file, back, ls2, &err));
        CHECK(back.size() == 1 && back[0].items.size() == 4);
        if (back.size() == 1 && back[0].items.size() == 4) {
            CHECK(back[0].items[0].type == ShapeType::Box && nearPt(back[0].items[0].pts[0], box.pts[0], 0.01));
            CHECK(back[0].items[1].type == ShapeType::OrientedBox);
            for (int k = 0; k < 4; ++k) CHECK(nearPt(back[0].items[1].pts[k], obb.pts[k], 0.01));
            CHECK(back[0].items[2].type == ShapeType::Polygon && back[0].items[2].pts.size() == 4);
            CHECK(back[0].items[3].type == ShapeType::Cuboid && back[0].items[3].pts.size() == 8);
        }
        CHECK(ls2.names == ls.names);
        std::printf("coco          roundtrip %s\n", failures ? "(failures so far)" : "ok");
    }

    // Class removal and merge renumber ids in every label file; COCO import through the project.
    {
        QTemporaryDir t2;
        QImage img(200, 100, QImage::Format_RGB32);
        img.fill(Qt::gray);
        img.save(t2.path() + "/p1.png");
        img.save(t2.path() + "/p2.png");
        Project p;
        CHECK(p.openDir(t2.path()));
        p.labels.names = {"a", "b", "c"};
        p.setTask(Task::Detect);
        ImageDoc x;
        p.loadDoc(p.images[0], x);
        x.items = {Annotation::box(0, QRectF(1, 1, 10, 10)), Annotation::box(1, QRectF(20, 20, 10, 10)), Annotation::box(2, QRectF(40, 40, 10, 10))};
        CHECK(p.saveDoc(x));
        p.loadDoc(p.images[1], x);
        x.items = {Annotation::box(2, QRectF(5, 5, 10, 10)), Annotation::box(1, QRectF(60, 60, 10, 10))};
        CHECK(p.saveDoc(x));
        const Project::Usage u = p.classUsage(1);
        CHECK(u.images == 2 && u.annotations == 2);

        QString err;
        CHECK(p.removeClass(1, -1, &err));  // delete "b"
        CHECK(p.labels.names == QStringList({"a", "c"}));
        ImageDoc y;
        p.loadDoc(p.images[0], y);
        CHECK(y.items.size() == 2 && y.items[0].classId == 0 && y.items[1].classId == 1);
        CHECK(lineCount(p.labelPath("yolo", p.images[0])) == 2);
        p.loadDoc(p.images[1], y);
        CHECK(y.items.size() == 1 && y.items[0].classId == 1);

        CHECK(p.removeClass(0, 1, &err));  // merge "a" into "c"
        CHECK(p.labels.names == QStringList({"c"}));
        p.loadDoc(p.images[0], y);
        CHECK(y.items.size() == 2 && y.items[0].classId == 0 && y.items[1].classId == 0);

        // COCO import into a fresh project, matched by file name
        ImageDoc ci;
        ci.path = t2.path() + "/p1.png";
        ci.size = QSize(200, 100);
        ci.items = {Annotation::box(0, QRectF(3, 4, 30, 20)), Annotation::polygon(1, {QPointF(50, 10), QPointF(90, 10), QPointF(70, 50)})};
        LabelSet cl;
        cl.names = {"x", "y"};
        CHECK(writeCoco(t2.path() + "/c.json", {ci}, cl));
        Project q;
        q.openDir(t2.path());
        q.setOutDir(t2.path() + "/labels2");
        q.labels.names.clear();
        q.setTask(Task::DetectSegment);
        CHECK(q.importCoco(t2.path() + "/c.json", true, &err) == 1);
        ImageDoc z;
        q.loadDoc(q.images[0], z);
        CHECK(z.items.size() == 2 && q.labels.names == QStringList({"x", "y"}));
        std::printf("class ops + coco import %s\n", failures ? "FAILED" : "ok");
    }

    // Full-project flow: save with two formats, reload from disk, export dataset.
    {
        QImage img(640, 480, QImage::Format_RGB32);
        img.fill(Qt::gray);
        for (int i = 0; i < 6; ++i) img.save(QString("%1/pic%2.png").arg(tmp.path()).arg(i));
        Project p;
        CHECK(p.openDir(tmp.path()));
        p.labels.names = {"car", "person"};
        p.setTask(Task::DetectSegment);
        CHECK(p.formats.contains("yolo-seg") && p.formats.contains("yolo"));
        ImageDoc doc;
        for (const QString& im : p.images) {
            CHECK(p.loadDoc(im, doc));
            doc.items = {box, poly};
            QString err;
            CHECK(p.saveDoc(doc, &err));
        }
        CHECK(QFile::exists(p.labelPath("yolo-seg", p.images[0])));
        CHECK(QFile::exists(p.labelPath("yolo", p.images[0])));
        ImageDoc back;
        CHECK(p.loadDoc(p.images[0], back));
        CHECK(back.items.size() == 2);  // sidecar keeps the box and the polygon distinct

        for (const QString& fmt : {QString("yolo-seg"), QString("coco")}) {
            Project::ExportOptions o;
            o.format = fmt;
            o.outDir = tmp.path() + "/export_" + fmt;
            QString err;
            CHECK(p.exportDataset(o, &err, nullptr));
            if (fmt == "coco") CHECK(QFile::exists(o.outDir + "/annotations/instances_train.json"));
            else {
                CHECK(QFile::exists(o.outDir + "/data.yaml"));
                CHECK(QDir(o.outDir + "/labels/train").entryList(QDir::Files).size() >= 4);
            }
        }
        std::printf("project flow  %s\n", failures ? "FAILED" : "ok");
    }
    return failures ? 1 : 0;
}
