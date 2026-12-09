// COCO RLE: decode against pycocotools ground truth, polygon conversion quality, COCO import path.
#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <cstdio>

#include "formats/Formats.h"
#include "formats/Rle.h"

using namespace lablee;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString path = QString(LABLEE_SOURCE_DIR) + "/tests/data/coco_rle.json";
    QFile f(path);
    CHECK(f.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonArray anns = root["annotations"].toArray();
    CHECK(anns.size() == 11);

    for (const QJsonValue& v : anns) {
        const QJsonObject a = v.toObject();
        const QString name = a["name"].toString();
        int w = 0, h = 0;
        QByteArray mask, err;
        QString e;
        CHECK(decodeCocoRle(a["segmentation"].toObject(), &w, &h, &mask, &e));
        const QByteArray packed = QByteArray::fromBase64(a["mask_b64"].toString().toLatin1());

        // bit for bit equality with the mask pycocotools encoded
        int diff = 0, ones = 0;
        int minx = w, miny = h, maxx = -1, maxy = -1;
        for (int i = 0; i < w * h; ++i) {
            const int expected = (uchar(packed[i / 8]) >> (7 - i % 8)) & 1;
            if (expected != mask[i]) ++diff;
            if (mask[i]) { ++ones; minx = std::min(minx, i % w); maxx = std::max(maxx, i % w); miny = std::min(miny, i / w); maxy = std::max(maxy, i / w); }
        }
        if (diff) std::printf("  %s: %d pixels differ\n", qPrintable(name), diff);
        CHECK(diff == 0);
        CHECK(ones == a["area"].toInt());
        if (ones) {
            const QJsonArray bb = a["bbox"].toArray();
            CHECK(std::abs(bb[0].toDouble() - minx) < 1e-6 && std::abs(bb[1].toDouble() - miny) < 1e-6);
            CHECK(std::abs(bb[2].toDouble() - (maxx - minx + 1)) < 1e-6 && std::abs(bb[3].toDouble() - (maxy - miny + 1)) < 1e-6);
        }

        // polygon quality: rasterize the polygons and compare with the mask
        const QVector<QPolygonF> polys = maskToPolygons(mask, w, h, 1.0, 4);
        if (name == "empty") { CHECK(polys.isEmpty()); continue; }
        if (name == "noise") continue;  // thousands of 1-pixel blobs: only decoding is checked
        CHECK(!polys.isEmpty());
        QImage img(w, h, QImage::Format_Grayscale8);
        img.fill(0);
        QPainter p(&img);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        for (const QPolygonF& poly : polys) p.drawPolygon(poly);
        p.end();
        int inter = 0, uni = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const bool a1 = mask[y * w + x], b1 = qGray(img.pixel(x, y)) > 127;
                inter += a1 && b1;
                uni += a1 || b1;
            }
        const double iou = uni ? double(inter) / uni : 1.0;
        std::printf("%-16s %3dx%-3d area %5d polygons %zu vertices %3d IoU %.3f\n", qPrintable(name), w, h, ones, size_t(polys.size()),
                    int(polys[0].size()), iou);
        // The ring keeps only its outer contour (holes are not representable), so its IoU is the ring/disc area ratio.
        CHECK(iou >= (name == "ring with hole" ? 0.70 : 0.93));
        if (name == "two blobs") CHECK(polys.size() == 2);
        if (name == "rect") CHECK(polys.size() == 1 && polys[0].size() == 4);
    }

    // The COCO reader turns every RLE blob into a polygon annotation and keeps the classes.
    QVector<ImageDoc> docs;
    LabelSet ls;
    QString err;
    CHECK(readCoco(path, docs, ls, &err));
    CHECK(docs.size() == 11);
    CHECK(ls.names == QStringList({"thing"}));
    int polygons = 0, boxes = 0;
    for (const ImageDoc& d : docs) for (const Annotation& a : d.items) { polygons += a.type == ShapeType::Polygon; boxes += a.type == ShapeType::Box; }
    CHECK(polygons >= 10 && boxes == 0);

    // Malformed RLE is rejected instead of crashing.
    int w, h;
    QByteArray m;
    QString e;
    CHECK(!decodeCocoRle(QJsonObject{{"size", QJsonArray{10, 10}}, {"counts", "!!!"}}, &w, &h, &m, &e));
    CHECK(!decodeCocoRle(QJsonObject{{"size", QJsonArray{10, 10}}, {"counts", QJsonArray{50, 60}}}, &w, &h, &m, &e));
    CHECK(!decodeCocoRle(QJsonObject{{"size", QJsonArray{0, 10}}, {"counts", QJsonArray{}}}, &w, &h, &m, &e));

    std::printf(failures ? "rle tests FAILED\n" : "rle tests ok\n");
    return failures ? 1 : 0;
}
