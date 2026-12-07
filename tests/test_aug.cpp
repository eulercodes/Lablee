// Augmentation checks: every geometric step must move labels together with pixels,
// and every catalog entry must run.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QTemporaryDir>
#include <cstdio>

#include "aug/Augment.h"
#include "core/Project.h"

using namespace lablee;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static Sample makeSample(ShapeType t) {
    Sample s;
    s.image = QImage(400, 300, QImage::Format_RGB32);
    s.image.fill(QColor(20, 20, 20));
    QPainter p(&s.image);
    p.fillRect(QRect(120, 90, 100, 60), QColor(250, 250, 250));
    p.end();
    switch (t) {
        case ShapeType::Box: s.items << Annotation::box(0, QRectF(120, 90, 100, 60)); break;
        case ShapeType::OrientedBox: s.items << Annotation::oriented(0, {QPointF(170, 120), 100, 60, 0}); break;
        case ShapeType::Polygon: s.items << Annotation::polygon(0, {QPointF(120, 90), QPointF(220, 90), QPointF(220, 150), QPointF(120, 150)}); break;
        case ShapeType::Cuboid: {
            QVector<QPointF> c = {{120, 90}, {220, 90}, {220, 150}, {120, 150}};
            for (int i = 0; i < 4; ++i) c << c[i];
            s.items << Annotation::cuboid(0, c);
            break;
        }
    }
    return s;
}

static QPointF centroid(const Annotation& a) {
    const QVector<QPointF> o = a.outline();
    QPointF c;
    for (const QPointF& p : o) c += p;
    return c / o.size();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // 1. Deterministic flip arithmetic.
    {
        std::mt19937 rng(1);
        QVector<AugStep> p = defaultPipeline();
        for (AugStep& s : p) if (s.id == "hflip") { s.enabled = true; s.prob = 1; }
        Sample out = augment(makeSample(ShapeType::Box), p, rng);
        CHECK(out.items.size() == 1);
        const QRectF b = out.items[0].bounds();
        CHECK(std::abs(b.left() - 180) < 1e-6 && std::abs(b.right() - 280) < 1e-6);
        CHECK(qGray(out.image.pixel(230, 120)) > 200 && qGray(out.image.pixel(150, 120)) < 60);
    }

    // 2. Every geometric step keeps labels glued to the pixels, for every shape type.
    const char* geo[] = {"hflip", "vflip", "rot90", "rotate", "scale", "translate", "shear", "perspective", "random_crop"};
    for (ShapeType t : {ShapeType::Box, ShapeType::OrientedBox, ShapeType::Polygon, ShapeType::Cuboid}) {
        for (const char* g : geo) {
            int survived = 0, bad = 0;
            for (int seed = 0; seed < 25; ++seed) {
                std::mt19937 rng(seed);
                QVector<AugStep> p = defaultPipeline();
                for (AugStep& s : p) if (s.id == g) { s.enabled = true; s.prob = 1; }
                Sample out = augment(makeSample(t), p, rng);
                for (const Annotation& a : out.items) {
                    ++survived;
                    const QPointF c = centroid(a);
                    if (c.x() < 2 || c.y() < 2 || c.x() > out.image.width() - 3 || c.y() > out.image.height() - 3) continue;
                    if (qGray(out.image.pixel(int(c.x()), int(c.y()))) < 150) ++bad;
                }
            }
            if (bad) std::printf("  %s on shape %d: %d of %d labels off the object\n", g, int(t), bad, survived);
            CHECK(bad == 0);
            CHECK(survived > 0);
        }
    }

    // 3. Mirror keeps cuboid / OBB corner semantics (front face TL stays top-left).
    {
        std::mt19937 rng(3);
        QVector<AugStep> p = defaultPipeline();
        for (AugStep& s : p) if (s.id == "hflip") { s.enabled = true; s.prob = 1; }
        Sample out = augment(makeSample(ShapeType::OrientedBox), p, rng);
        const Obb o = out.items[0].obb();
        CHECK(std::abs(o.w - 100) < 1e-6 && std::abs(o.h - 60) < 1e-6);
        CHECK(std::abs(std::abs(o.angle)) < 1e-6);
    }

    // 4. Every catalog entry runs on its own; sizes stay sane.
    {
        int ran = 0;
        for (const AugSpec& spec : augCatalog()) {
            std::mt19937 rng(7);
            QVector<AugStep> p = defaultPipeline();
            for (AugStep& s : p) if (s.id == spec.id) { s.enabled = true; s.prob = 1; }
            Sample in = makeSample(ShapeType::Box);
            SampleProvider prov = [&](Sample& o) { o = makeSample(ShapeType::Box); return true; };
            Sample out = augment(in, p, rng, prov);
            CHECK(!out.image.isNull());
            CHECK(out.image.width() > 0 && out.image.height() > 0);
            ++ran;
        }
        std::printf("catalog entries run: %d\n", ran);
        CHECK(ran >= 27);
    }

    // 5. Mosaic yields a full canvas with labels from several tiles.
    {
        std::mt19937 rng(11);
        QVector<AugStep> p = defaultPipeline();
        for (AugStep& s : p) if (s.id == "mosaic") { s.enabled = true; s.prob = 1; }
        SampleProvider prov = [&](Sample& o) { o = makeSample(ShapeType::Box); return true; };
        Sample out = augment(makeSample(ShapeType::Box), p, rng, prov);
        CHECK(out.image.size() == QSize(400, 300));
        CHECK(out.items.size() >= 2);
        for (const Annotation& a : out.items) {
            const QRectF b = a.bounds();
            CHECK(b.left() >= -1e-6 && b.right() <= 400 + 1e-6 && b.top() >= -1e-6 && b.bottom() <= 300 + 1e-6);
        }
    }

    // 6. Pipeline JSON round trip and presets.
    {
        const QVector<AugStep> h = presetPipeline("heavy");
        const QVector<AugStep> back = pipelineFromJson(pipelineToJson(h));
        CHECK(back.size() == h.size());
        int en = 0, en2 = 0;
        for (int i = 0; i < h.size(); ++i) { en += h[i].enabled; en2 += back[i].enabled; CHECK(std::abs(h[i].prob - back[i].prob) < 1e-9); }
        CHECK(en == en2 && en > 15);
    }

    // 7. Full dataset job on disk.
    {
        QTemporaryDir tmp;
        for (int i = 0; i < 4; ++i) makeSample(ShapeType::Box).image.save(QString("%1/im%2.png").arg(tmp.path()).arg(i));
        Project pr;
        pr.openDir(tmp.path());
        pr.labels.names = {"thing"};
        for (const QString& im : pr.images) {
            ImageDoc d;
            pr.loadDoc(im, d);
            d.items = makeSample(ShapeType::Box).items;
            pr.saveDoc(d);
        }
        AugJobOptions o;
        o.outDir = tmp.path() + "/aug";
        o.copies = 3;
        o.pipeline = presetPipeline("heavy");
        QString err;
        CHECK(runAugmentJob(pr, o, &err, nullptr));
        CHECK(QDir(o.outDir + "/images").entryList(QDir::Files).size() == 16);
        CHECK(QDir(o.outDir + "/labels").entryList(QDir::Files).size() == 16);
        CHECK(QFile::exists(o.outDir + "/data.yaml"));
    }
    std::printf(failures ? "augment tests FAILED\n" : "augment tests ok\n");
    return failures ? 1 : 0;
}
