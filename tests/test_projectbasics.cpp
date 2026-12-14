// Project basics: label status counting (what the image list shows) and class reordering with renumbering.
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
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static void spit(const QString& p, const QByteArray& b) { QDir().mkpath(QFileInfo(p).absolutePath()); QFile f(p); f.open(QIODevice::WriteOnly | QIODevice::Truncate); f.write(b); }
static QByteArray slurp(const QString& p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // ---- status: counts per canonical source
    {
        QTemporaryDir tmp;
        QImage img(100, 80, QImage::Format_RGB32);
        img.fill(Qt::gray);
        for (const char* n : {"none", "bg", "side", "yolo", "voc", "dota", "bad"}) img.save(QString("%1/%2.png").arg(tmp.path(), n));
        Project p;
        p.openDir(tmp.path());
        p.labels.names = {"a", "b"};
        p.formats = {"yolo", "voc", "dota"};
        auto path = [&](const char* n) { return tmp.path() + "/" + n + ".png"; };
        const LabelLocator L = p.locator();

        CHECK(!L.status(path("none"), true).hasFiles);
        spit(L.labelPath("yolo", path("bg")), "");  // a label file with no objects: a background image
        const LabelStatus bg = L.status(path("bg"), true);
        CHECK(bg.hasFiles && bg.count == 0);

        ImageDoc d;
        p.loadDoc(path("side"), d);
        d.items = {Annotation::box(0, QRectF(5, 5, 20, 20)), Annotation::box(1, QRectF(30, 30, 20, 20)), Annotation::polygon(0, {QPointF(1, 1), QPointF(40, 2), QPointF(20, 30)})};
        CHECK(p.saveDoc(d));
        CHECK(L.status(path("side"), true).count == 3 && L.status(path("side"), false).hasFiles);

        spit(L.labelPath("yolo", path("yolo")), "0 0.5 0.5 0.2 0.2\n1 0.3 0.3 0.1 0.1\n\n");
        CHECK(L.status(path("yolo"), true).count == 2);
        spit(L.labelPath("voc", path("voc")), "<annotation><object><name>a</name></object><object><name>b</name></object><object><name>a</name></object></annotation>");
        CHECK(L.status(path("voc"), true).count == 3);
        spit(L.labelPath("dota", path("dota")), "imagesource:x\ngsd:1\n1 1 2 1 2 2 1 2 a 0\n3 3 4 3 4 4 3 4 b 0\n");
        CHECK(L.status(path("dota"), true).count == 2);
        // corrupt sidecar falls back to the export
        spit(L.sidecarPath(path("bad")), "{ broken");
        spit(L.labelPath("yolo", path("bad")), "0 0.5 0.5 0.2 0.2\n");
        const LabelStatus bad = L.status(path("bad"), true);
        CHECK(bad.hasFiles && bad.count == 1);
        std::printf("label status ok\n");
    }

    // ---- reorder classes: every file follows
    {
        QTemporaryDir tmp;
        QImage img(100, 80, QImage::Format_RGB32);
        img.fill(Qt::gray);
        img.save(tmp.path() + "/one.png");
        img.save(tmp.path() + "/two.png");
        img.save(tmp.path() + "/empty.png");
        Project p;
        p.openDir(tmp.path());
        p.labels.names = {"a", "b", "c"};
        p.formats = {"yolo", "voc"};
        ImageDoc d;
        p.loadDoc(p.images[1], d);  // one.png
        d.items = {Annotation::box(0, QRectF(5, 5, 20, 20)), Annotation::box(1, QRectF(30, 30, 20, 20)), Annotation::box(2, QRectF(50, 5, 20, 20))};
        CHECK(p.saveDoc(d));
        p.loadDoc(p.images[2], d);  // two.png
        d.items = {Annotation::box(2, QRectF(5, 5, 20, 20)), Annotation::box(2, QRectF(40, 40, 20, 20))};
        CHECK(p.saveDoc(d));
        const QByteArray yoloBefore = slurp(p.labelPath("yolo", p.images[1]));

        // cancelling while loading changes nothing
        QString err;
        CHECK(!p.moveClass(0, 2, &err, [](int, int) { return false; }));
        CHECK(p.labels.names == QStringList({"a", "b", "c"}) && slurp(p.labelPath("yolo", p.images[1])) == yoloBefore);

        int calls = 0;
        CHECK(p.moveClass(0, 2, &err, [&](int, int) { ++calls; return true; }));  // a b c -> b c a
        CHECK(p.labels.names == QStringList({"b", "c", "a"}) && calls > 0);
        ImageDoc back;
        p.loadDoc(p.images[1], back);
        CHECK(back.items.size() == 3 && back.items[0].classId == 2 && back.items[1].classId == 0 && back.items[2].classId == 1);
        p.loadDoc(p.images[2], back);
        CHECK(back.items.size() == 2 && back.items[0].classId == 1 && back.items[1].classId == 1);
        // the exports agree with the sidecar: first line was class a (0), now 2
        const QList<QByteArray> lines = slurp(p.labelPath("yolo", p.images[1])).split('\n');
        CHECK(lines[0].startsWith("2 ") && lines[1].startsWith("0 ") && lines[2].startsWith("1 "));
        CHECK(slurp(p.labelPath("voc", p.images[1])).contains("<name>a</name>"));
        CHECK(slurp(p.outDir + "/classes.txt") == "b\nc\na\n");

        // move back up: b c a -> a b c
        CHECK(p.moveClass(2, 0, &err));
        CHECK(p.labels.names == QStringList({"a", "b", "c"}));
        p.loadDoc(p.images[1], back);
        CHECK(back.items[0].classId == 0 && back.items[1].classId == 1 && back.items[2].classId == 2);
        CHECK(p.moveClass(1, 1));                       // no-op
        CHECK(!p.moveClass(0, 5, &err) && !err.isEmpty());  // out of range
        std::printf("reorder classes ok\n");
    }
    std::printf(failures ? "project basics tests FAILED\n" : "project basics tests ok\n");
    return failures ? 1 : 0;
}
