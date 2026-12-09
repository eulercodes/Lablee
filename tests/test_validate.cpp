// Validator: every check is exercised with a deliberately broken dataset; fixes are verified by re-validating.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <cstdio>

#include "core/Project.h"
#include "core/Validator.h"
#include "formats/Formats.h"

using namespace lablee;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static void spit(const QString& p, const QByteArray& b) { QDir().mkpath(QFileInfo(p).absolutePath()); QFile f(p); f.open(QIODevice::WriteOnly | QIODevice::Truncate); f.write(b); }
static QImage makeImage(int seed) {
    QImage img(200, 100, QImage::Format_RGB32);
    img.fill(QColor(30 + seed * 7 % 200, 60, 90));
    QPainter p(&img);
    p.fillRect(QRect(10 + seed * 3, 10, 40, 30), Qt::white);
    return img;
}
static int countCode(const ValidationReport& r, const QString& code, const QString& imageContains = QString()) {
    int n = 0;
    for (const Issue& i : r.issues) if (i.code == code && (imageContains.isEmpty() || i.image.contains(imageContains) || i.file.contains(imageContains))) ++n;
    return n;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // ---- project validation on raw YOLO files
    {
        QTemporaryDir tmp;
        for (const char* n : {"ok1", "oob", "deg", "cls", "bad", "dup", "nolabel"}) makeImage(1).save(QString("%1/%2.png").arg(tmp.path(), n));
        spit(tmp.path() + "/corrupt.png", "this is not a png");
        Project p;
        CHECK(p.openDir(tmp.path()));
        p.labels.names = {"a", "b"};
        p.setTask(Task::Detect);
        p.sidecar = false;
        const QString L = p.outDir + "/yolo/";
        spit(L + "ok1.txt", "0 0.5 0.5 0.2 0.2\n1 0.2 0.2 0.1 0.1\n");
        spit(L + "oob.txt", "0 0.95 0.5 0.2 0.2\n");
        spit(L + "deg.txt", "0 0.5 0.5 0 0.1\n");
        spit(L + "cls.txt", "5 0.5 0.5 0.2 0.2\n");
        spit(L + "bad.txt", "0 0.5 0.5\nfoo bar baz qux 1\n0 0.5 0.5 0.2 0.2\n0 0.5 nan 0.2 0.2\n");
        spit(L + "dup.txt", "0 0.5 0.5 0.2 0.2\n0 0.5 0.5 0.2 0.2\n1 0.5 0.5 0.2 0.2\n");
        spit(L + "ghost.txt", "0 0.5 0.5 0.2 0.2\n");

        const ValidationReport r = validateProject(p, ValidateOptions());
        std::printf("%s", qPrintable(reportToText(r)));
        CHECK(countCode(r, "coord-out", "oob") == 1);
        CHECK(countCode(r, "degenerate", "deg") == 1);
        CHECK(countCode(r, "class-invalid", "cls") == 1);
        CHECK(countCode(r, "label-line-invalid", "bad") == 3);
        CHECK(countCode(r, "duplicate", "dup") == 1);
        CHECK(countCode(r, "class-conflict", "dup") == 1);
        CHECK(countCode(r, "pair-missing-label", "nolabel") == 1);
        CHECK(countCode(r, "image-unreadable", "corrupt") == 1);
        CHECK(countCode(r, "pair-orphan-label", "ghost") == 1);
        CHECK(countCode(r, "coord-out", "ok1") + countCode(r, "degenerate", "ok1") + countCode(r, "duplicate", "ok1") == 0);
        CHECK(r.hasErrors());
        const QByteArray js = reportToJson(r);
        CHECK(js.contains("\"issues\"") && reportToCsv(r).startsWith("severity,code"));

        // automatic fixes: clamp, remove degenerate, remove duplicates; class problems stay
        FixResult fx = fixProject(p, QStringList(), FixOptions());
        CHECK(fx.error.isEmpty());
        CHECK(fx.clamped >= 1 && fx.removedDegenerate >= 1 && fx.removedDuplicates >= 1);
        const ValidationReport r2 = validateProject(p, ValidateOptions());
        CHECK(countCode(r2, "coord-out", "oob") == 0);
        CHECK(countCode(r2, "degenerate", "deg") == 0);
        CHECK(countCode(r2, "duplicate", "dup") == 0);
        CHECK(countCode(r2, "class-invalid", "cls") == 1);
        std::printf("fixes: %d clamped, %d degenerate removed, %d duplicates removed\n", fx.clamped, fx.removedDegenerate, fx.removedDuplicates);
    }

    // ---- polygons and rotated shapes through the canonical sidecar
    {
        QTemporaryDir tmp;
        makeImage(2).save(tmp.path() + "/p.png");
        Project p;
        p.openDir(tmp.path());
        p.labels.names = {"a"};
        p.setTask(Task::DetectSegment);
        ImageDoc d;
        p.loadDoc(p.images[0], d);
        d.items = {
            Annotation::polygon(0, {QPointF(10, 10), QPointF(10, 10), QPointF(10, 10)}),                                       // degenerate
            Annotation::polygon(0, {QPointF(20, 20), QPointF(80, 80), QPointF(80, 20), QPointF(20, 80)}),                    // bow tie
            Annotation::polygon(0, {QPointF(150, 10), QPointF(260, 10), QPointF(200, 90)}),                                    // outside
            Annotation::oriented(0, {QPointF(195, 50), 60, 20, 0.3}),                                                          // rotated, outside
            Annotation::box(0, QRectF(100, 40, 30, 30)),
        };
        QString err;
        CHECK(p.saveDoc(d, &err));
        ValidateOptions o;
        o.pairs = false;
        const ValidationReport r = validateProject(p, o);
        std::printf("%s", qPrintable(reportToText(r)));
        CHECK(countCode(r, "degenerate") == 2);  // identical-point polygon and the bow tie
        int rotatedNotFixable = 0, polyFixable = 0;
        for (const Issue& i : r.issues) {
            if (i.code == "coord-out" && i.index == 3 && !i.fixable) ++rotatedNotFixable;
            if (i.code == "coord-out" && i.index == 2 && i.fixable) ++polyFixable;
        }
        CHECK(rotatedNotFixable == 1 && polyFixable == 1);
        FixResult fx = fixProject(p, QStringList(), FixOptions());
        CHECK(fx.removedDegenerate == 1 && fx.clamped == 1);
        ImageDoc back;
        p.loadDoc(p.images[0], back);
        CHECK(back.items.size() == 4);
        for (const Annotation& a : back.items)
            if (a.type == ShapeType::Polygon) for (const QPointF& q : a.pts) CHECK(q.x() <= back.size.width() + 1e-6);
    }

    // ---- exported dataset: pairs, class ids, leakage, coverage
    {
        QTemporaryDir tmp;
        const QString R = tmp.path();
        for (const char* d : {"/images/train", "/images/val", "/images/test"}) QDir().mkpath(R + d);
        makeImage(1).save(R + "/images/train/a.png");
        makeImage(2).save(R + "/images/train/b.png");
        makeImage(3).save(R + "/images/train/c.png");
        makeImage(1).save(R + "/images/val/leaked.png");  // same pixels as train/a.png
        makeImage(4).save(R + "/images/val/v.png");
        makeImage(5).save(R + "/images/val/b.png");        // same name as train/b.png, different content
        QDir().mkpath(R + "/images/test");
        spit(R + "/data.yaml", "path: x\ntrain: images/train\nval: images/val\nnames:\n  0: car\n  1: person\n  2: bike\n");
        spit(R + "/labels/train/a.txt", "0 0.5 0.5 0.2 0.2\n1 0.3 0.3 0.1 0.1\n2 0.6 0.6 0.1 0.1\n");
        spit(R + "/labels/train/b.txt", "0 0.5 0.5 0.2 0.2\n");
        // c.png has no label
        spit(R + "/labels/val/leaked.txt", "0 0.5 0.5 0.2 0.2\n");
        spit(R + "/labels/val/v.txt", "9 0.5 0.5 0.2 0.2\n");
        spit(R + "/labels/val/b.txt", "0 0.5 0.5 0.2 0.2\n");
        spit(R + "/labels/val/orphan.txt", "0 0.5 0.5 0.2 0.2\n");
        const ValidationReport r = validateDataset(R, "yolo");
        std::printf("%s", qPrintable(reportToText(r)));
        CHECK(countCode(r, "split-missing-label", "c.png") == 1);
        CHECK(countCode(r, "split-orphan-label", "orphan") == 1);
        CHECK(countCode(r, "class-invalid", "v.png") == 1);
        CHECK(countCode(r, "split-leak") == 1);
        CHECK(countCode(r, "split-name-collision") == 1);
        CHECK(countCode(r, "split-empty") == 1);
        CHECK(countCode(r, "split-class-missing") >= 1);  // person and bike never appear in val
        CHECK(r.summary.size() == 3);
    }
    std::printf(failures ? "validate tests FAILED\n" : "validate tests ok\n");
    return failures ? 1 : 0;
}
