// Dataset consistency: atomic writes, canonical sidecar, external edit detection, revision conflicts.
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <cstdio>

#include "core/FileUtil.h"
#include "core/Project.h"
#include "formats/Formats.h"

using namespace lablee;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static QByteArray slurp(const QString& p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
static void spit(const QString& p, const QByteArray& b) { QFile f(p); f.open(QIODevice::WriteOnly | QIODevice::Truncate); f.write(b); }

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    QImage img(200, 100, QImage::Format_RGB32);
    img.fill(Qt::gray);
    const QString imgPath = tmp.path() + "/a.png";
    img.save(imgPath);

    // 1. Atomic writer: a failed write leaves the old file untouched and no temporary files behind.
    {
        const QString f = tmp.path() + "/atomic/x.txt";
        QString err;
        CHECK(writeFileAtomic(f, "old", &err));
        CHECK(slurp(f) == "old");
        CHECK(writeFileAtomic(f, QByteArray(3 * 1024 * 1024, 'n'), &err));
        CHECK(slurp(f).size() == 3 * 1024 * 1024);
        CHECK(writeFileAtomic(f, "new", &err));
        CHECK(QDir(tmp.path() + "/atomic").entryList(QDir::Files | QDir::Hidden).size() == 1);
        // parent "directory" is a regular file: the write must fail without touching anything
        spit(tmp.path() + "/blocker", "x");
        CHECK(!writeFileAtomic(tmp.path() + "/blocker/child.txt", "data", &err));
        CHECK(slurp(f) == "new");
    }

    auto makeProject = [&](Project& p) {
        CHECK(p.openDir(tmp.path()));
        p.labels.names = {"car", "person"};
        p.setTask(Task::DetectSegment);  // yolo-seg + yolo
    };
    Project A;
    makeProject(A);
    ImageDoc d;
    LoadInfo li;

    // 2. First save: revision 1, sidecar records both exports with their hashes.
    CHECK(A.loadDoc(imgPath, d, &li));
    CHECK(li.source == "none" && d.revision == 0);
    d.items = {Annotation::box(0, QRectF(10, 10, 50, 40)), Annotation::polygon(1, {QPointF(80, 10), QPointF(150, 20), QPointF(120, 80)})};
    QString err;
    CHECK(A.saveDocChecked(d, &err) == SaveStatus::Ok);
    CHECK(d.revision == 1);
    const QString yoloFile = A.labelPath("yolo", imgPath);
    CHECK(QFile::exists(yoloFile) && QFile::exists(A.labelPath("yolo-seg", imgPath)));
    CHECK(A.loadDoc(imgPath, d, &li));
    CHECK(li.source == "sidecar" && li.externallyModified.isEmpty() && d.revision == 1 && d.items.size() == 2);

    // 3. Editing an export outside Lablee is detected; the sidecar stays canonical unless the user picks the file.
    spit(yoloFile, "0 0.5 0.5 0.2 0.2\n1 0.1 0.1 0.1 0.1\n0 0.9 0.9 0.05 0.05\n");
    CHECK(A.loadDoc(imgPath, d, &li));
    CHECK(li.externallyModified == QStringList({"yolo"}));
    CHECK(d.items.size() == 2 && li.source == "sidecar");
    CHECK(A.loadDoc(imgPath, d, &li, "yolo"));
    CHECK(li.source == "yolo" && d.items.size() == 3);
    CHECK(A.saveDocChecked(d, &err) == SaveStatus::Ok);  // saving resolves the difference
    CHECK(A.loadDoc(imgPath, d, &li));
    CHECK(li.externallyModified.isEmpty());

    // 4. Two sessions: the second writer is refused unless it forces.
    Project B;
    makeProject(B);
    ImageDoc da, db;
    CHECK(A.loadDoc(imgPath, da));
    CHECK(B.loadDoc(imgPath, db));
    db.items.removeLast();
    CHECK(B.saveDocChecked(db, &err) == SaveStatus::Ok);
    da.items << Annotation::box(0, QRectF(1, 1, 5, 5));
    CHECK(A.saveDocChecked(da, &err) == SaveStatus::Conflict);
    CHECK(err.contains("another session"));
    CHECK(A.saveDocChecked(da, &err, true) == SaveStatus::Ok);
    CHECK(A.diskRevision(imgPath) == da.revision && da.revision > db.revision);

    // 5. A corrupt sidecar falls back to the exports instead of losing the labels.
    spit(A.sidecarPath(imgPath), "{ this is not json");
    CHECK(A.loadDoc(imgPath, d, &li));
    CHECK(li.sidecarCorrupt && li.source != "sidecar" && !d.items.isEmpty());
    CHECK(A.saveDocChecked(d, &err) == SaveStatus::Ok);  // a corrupt sidecar does not block saving
    CHECK(A.loadDoc(imgPath, d, &li) && !li.sidecarCorrupt);

    // 6. Replacing the image is flagged.
    QImage other(300, 150, QImage::Format_RGB32);
    other.fill(Qt::blue);
    other.save(imgPath);
    CHECK(A.loadDoc(imgPath, d, &li));
    CHECK(li.imageChanged);
    img.save(imgPath);

    // 7. Without a sidecar the source is decided by format order, not timestamps.
    {
        Project C;
        makeProject(C);
        C.sidecar = false;
        CHECK(C.formats.size() == 2 && C.formats[0] == "yolo-seg");
        spit(C.labelPath("yolo-seg", imgPath), "0 0.1 0.1 0.3 0.1 0.3 0.4\n");
        spit(C.labelPath("yolo", imgPath), "0 0.5 0.5 0.2 0.2\n1 0.7 0.7 0.1 0.1\n");
        QFile(C.labelPath("yolo-seg", imgPath)).setFileTime(QDateTime::currentDateTime().addDays(-30), QFileDevice::FileModificationTime);
        ImageDoc dc;
        LoadInfo lc;
        CHECK(C.loadDoc(imgPath, dc, &lc));
        CHECK(lc.source == "yolo-seg" && dc.items.size() == 1);  // older file wins because it is first in the format order
        CHECK(!lc.warnings.isEmpty());
    }

    // 8. Saving never leaves temporary files in the label folders.
    {
        int stray = 0;
        QDirIterator it(tmp.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) { const QString f = it.next(); if (f.contains(".tmp") || f.contains("~") || f.endsWith(".new")) ++stray; }
        CHECK(stray == 0);
    }
    std::printf(failures ? "consistency tests FAILED\n" : "consistency tests ok\n");
    return failures ? 1 : 0;
}
