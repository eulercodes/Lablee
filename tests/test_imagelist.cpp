// Image list model: status text with async counts, filters, filtered stepping, refresh after saving.
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>

#include "core/Project.h"
#include "ui/ImageListModel.h"

using namespace lablee;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static void spit(const QString& p, const QByteArray& b) { QDir().mkpath(QFileInfo(p).absolutePath()); QFile f(p); f.open(QIODevice::WriteOnly | QIODevice::Truncate); f.write(b); }

static QString statusOf(ImageListModel& m, int image, const QString& want) {
    QElapsedTimer t;
    t.start();
    QString s;
    while (t.elapsed() < 5000) {
        const QModelIndex ix = m.indexForImage(image);
        s = ix.isValid() ? ix.data(ImageListModel::StatusTextRole).toString() : QString("(hidden)");
        if (s == want) break;
        QTest::qWait(10);
    }
    return s;
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    QImage img(60, 40, QImage::Format_RGB32);
    img.fill(Qt::gray);
    for (int i = 0; i < 8; ++i) img.save(QString("%1/img%2.png").arg(tmp.path()).arg(i));

    Project p;
    p.openDir(tmp.path());
    p.labels.names = {"a", "b"};
    p.formats = {"yolo"};
    auto labelWith = [&](int i, int n) {
        ImageDoc d;
        p.loadDoc(p.images[i], d);
        for (int k = 0; k < n; ++k) d.items << Annotation::box(k % 2, QRectF(2 + k * 5, 2, 4, 4));
        CHECK(p.saveDoc(d));
    };
    labelWith(1, 3);                                        // sidecar and yolo
    spit(p.labelPath("yolo", p.images[2]), "0 0.5 0.5 0.2 0.2\n");  // yolo only, no sidecar
    spit(p.labelPath("yolo", p.images[4]), "");             // labeled, no objects: a background image
    labelWith(6, 2);

    ThumbnailService thumbs(32);
    QTemporaryDir cache;
    thumbs.setCacheDir(cache.path());
    ImageListModel m(&p, &thumbs);
    m.reload();
    CHECK(m.rowCount() == 8 && m.visibleCount() == 8 && m.totalCount() == 8);
    CHECK(m.data(m.index(0), Qt::DisplayRole).toString() == "img0.png");

    // status text arrives asynchronously
    CHECK(m.data(m.index(0), ImageListModel::StatusTextRole).toString() == "not labeled");
    CHECK(statusOf(m, 1, "3 objects") == "3 objects");
    CHECK(statusOf(m, 2, "1 object") == "1 object");
    CHECK(statusOf(m, 4, "background") == "background");
    CHECK(statusOf(m, 6, "2 objects") == "2 objects");
    CHECK(!m.data(m.index(3), ImageListModel::LabeledRole).toBool() && m.data(m.index(1), ImageListModel::LabeledRole).toBool());

    // filters
    m.setFilter(ImageListModel::Filter::Labeled);
    CHECK(m.rowCount() == 4 && m.imageForRow(0) == 1 && m.imageForRow(3) == 6);
    CHECK(m.indexForImage(0).isValid() == false && m.indexForImage(4).isValid());
    CHECK(m.step(1, 1) == 2 && m.step(6, 1) == -1 && m.step(0, 1) == 1 && m.step(2, -1) == 1 && m.step(1, -1) == -1 && m.step(7, -1) == 6);
    m.setFilter(ImageListModel::Filter::NotLabeled);
    CHECK(m.rowCount() == 4 && m.imageForRow(0) == 0 && m.imageForRow(1) == 3 && m.imageForRow(2) == 5 && m.imageForRow(3) == 7);
    CHECK(m.step(0, 1) == 3 && m.step(7, 1) == -1 && m.step(4, -1) == 3);
    CHECK(!m.hasProblemData());
    m.setProblemImages({p.images[3], p.images[6]});
    CHECK(m.hasProblemData());
    m.setFilter(ImageListModel::Filter::Problems);
    CHECK(m.rowCount() == 2 && m.imageForRow(0) == 3 && m.imageForRow(1) == 6);
    m.setProblemImages({p.images[5]});  // new validation results while the filter is active
    CHECK(m.rowCount() == 1 && m.imageForRow(0) == 5);

    // saving changes the status of one row without rescanning
    m.setFilter(ImageListModel::Filter::All);
    CHECK(m.data(m.index(0), ImageListModel::StatusTextRole).toString() == "not labeled");
    labelWith(0, 1);
    m.imageChanged(0);
    CHECK(statusOf(m, 0, "1 object") == "1 object");
    labelWith(1, 5);
    m.imageChanged(1);
    CHECK(statusOf(m, 1, "8 objects") == "8 objects");  // the helper appends 5 to the 3 already there
    m.setFilter(ImageListModel::Filter::NotLabeled);  // switching the filter looks at the disk again
    CHECK(m.rowCount() == 3);

    // reloading for another folder invalidates everything
    QTemporaryDir other;
    img.save(other.path() + "/z.png");
    p.openDir(other.path());
    m.setFilter(ImageListModel::Filter::All);
    m.reload();
    CHECK(m.rowCount() == 1 && m.data(m.index(0), Qt::DisplayRole).toString() == "z.png");
    CHECK(statusOf(m, 0, "not labeled") == "not labeled");

    std::printf(failures ? "image list tests FAILED\n" : "image list tests ok\n");
    return failures ? 1 : 0;
}
