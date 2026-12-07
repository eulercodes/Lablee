#include "Project.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <random>

#include "formats/Formats.h"

namespace lablee {

QStringList Project::imageFilters() {
    QStringList f;
    for (const QByteArray& b : QImageReader::supportedImageFormats()) f << "*." + QString::fromLatin1(b).toLower();
    return f;
}

QString Project::metaPath() const { return outDir + "/.lablee/project.json"; }

QString Project::sidecarPath(const QString& image) const {
    return outDir + "/.lablee/" + QFileInfo(image).completeBaseName() + ".json";
}

QString Project::labelPath(const QString& fmt, const QString& image) const {
    const FormatInfo* fi = formatInfo(fmt);
    const QString base = QFileInfo(image).completeBaseName() + "." + (fi ? fi->ext : "txt");
    return outDir + "/" + fmt + "/" + base;  // one folder per format: yolo, yolo-seg, voc ... never collide
}

bool Project::openDir(const QString& dir) {
    imageDir = QDir(dir).absolutePath();
    outDir = imageDir + "/labels";
    images.clear();
    QCollator coll;
    coll.setNumericMode(true);
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    QStringList names = QDir(imageDir).entryList(imageFilters(), QDir::Files, QDir::Name);
    std::sort(names.begin(), names.end(), [&](const QString& a, const QString& b) { return coll.compare(a, b) < 0; });
    for (const QString& n : names) images << imageDir + "/" + n;
    labels = LabelSet();
    loadMeta();
    return !images.isEmpty();
}

void Project::setOutDir(const QString& dir) {
    outDir = QDir(dir).absolutePath();
    loadMeta();
}

void Project::setTask(Task t) {
    formatsByTask_[taskId(task)] = formats;
    task = t;
    formats = formatsByTask_.value(taskId(t), defaultFormats(t));
}

void Project::loadMeta() {
    QFile f(metaPath());
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        task = taskFromId(o["task"].toString(), task);
        sidecar = o["sidecar"].toBool(true);
        labels.names.clear();
        for (const QJsonValue& v : o["classes"].toArray()) labels.names << v.toString();
        formatsByTask_.clear();
        const QJsonObject fm = o["formats"].toObject();
        for (const QString& k : fm.keys()) {
            QStringList l;
            for (const QJsonValue& v : fm[k].toArray()) if (formatInfo(v.toString())) l << v.toString();
            formatsByTask_[k] = l;
        }
    } else if (labels.names.isEmpty()) {
        for (const QString& p : {outDir + "/classes.txt", imageDir + "/classes.txt"}) {
            QFile c(p);
            if (!c.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
            while (!c.atEnd()) {
                const QString n = QString::fromUtf8(c.readLine()).trimmed();
                if (!n.isEmpty()) labels.names << n;
            }
            break;
        }
    }
    formats = formatsByTask_.value(taskId(task), defaultFormats(task));
    if (formats.isEmpty()) formats = defaultFormats(task);
}

void Project::saveMeta() const {
    QDir().mkpath(outDir + "/.lablee");
    QJsonObject fm = {};
    QMap<QString, QStringList> all = formatsByTask_;
    all[taskId(task)] = formats;
    for (auto it = all.begin(); it != all.end(); ++it) fm[it.key()] = QJsonArray::fromStringList(it.value());
    QJsonObject o{{"version", 1}, {"task", taskId(task)}, {"sidecar", sidecar},
                  {"classes", QJsonArray::fromStringList(labels.names)}, {"formats", fm}};
    QFile f(metaPath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(QJsonDocument(o).toJson());
    QFile c(outDir + "/classes.txt");
    if (!labels.names.isEmpty() && c.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        c.write((labels.names.join('\n') + '\n').toUtf8());
}

bool Project::hasLabels(const QString& image) const {
    if (sidecar && QFileInfo::exists(sidecarPath(image))) return true;
    for (const QString& f : formats) if (QFileInfo::exists(labelPath(f, image))) return true;
    return false;
}

bool Project::loadDoc(const QString& image, ImageDoc& doc) {
    QImageReader r(image);
    r.setAutoTransform(true);
    doc = ImageDoc();
    doc.path = image;
    doc.size = r.size();
    if (!doc.size.isValid()) return false;
    // Pick the most recently written label file among the sidecar and enabled formats.
    QString bestFmt, bestPath;
    QDateTime best;
    auto consider = [&](const QString& fmt, const QString& path) {
        const QFileInfo fi(path);
        if (fi.exists() && (best.isNull() || fi.lastModified() > best)) { best = fi.lastModified(); bestFmt = fmt; bestPath = path; }
    };
    if (sidecar) consider("lablee", sidecarPath(image));
    for (const QString& f : formats) if (formatInfo(f) && formatInfo(f)->perImage) consider(f, labelPath(f, image));
    if (bestPath.isEmpty()) return true;
    return readLabels(bestFmt, bestPath, doc, labels);
}

bool Project::saveDoc(const ImageDoc& doc, QString* err) {
    for (const QString& f : formats) {
        const FormatInfo* fi = formatInfo(f);
        if (!fi || !fi->perImage) continue;
        if (!writeLabels(f, labelPath(f, doc.path), doc, labels, err)) return false;
    }
    if (sidecar && !writeLabels("lablee", sidecarPath(doc.path), doc, labels, err)) return false;
    saveMeta();
    return true;
}

bool Project::exportDataset(const ExportOptions& o, QString* err, const std::function<bool(int, int)>& progress) {
    const FormatInfo* fi = formatInfo(o.format);
    if (!fi) { if (err) *err = "Unknown format"; return false; }
    QVector<ImageDoc> docs;
    for (const QString& img : images) {
        ImageDoc d;
        if (!loadDoc(img, d)) continue;
        if (d.items.isEmpty() && !o.includeUnlabeled) continue;
        docs << d;
    }
    if (docs.isEmpty()) { if (err) *err = "No labeled images to export"; return false; }

    std::mt19937 rng(o.seed);
    std::shuffle(docs.begin(), docs.end(), rng);
    const int n = docs.size();
    int nVal = int(std::round(n * o.val));
    int nTest = o.test > 0 ? int(std::round(n * o.test)) : 0;
    int nTrain = n - nVal - nTest;
    if (nTrain < 1) { nTrain = n; nVal = nTest = 0; }
    QMap<QString, QVector<ImageDoc>> splits;
    for (int i = 0; i < n; ++i)
        splits[i < nTrain ? "train" : (i < nTrain + nVal ? "val" : "test")] << docs[i];

    int done = 0;
    const int total = n;
    for (auto it = splits.begin(); it != splits.end(); ++it) {
        const QString split = it.key();
        if (o.format == "coco") {
            if (!writeCoco(o.outDir + "/annotations/instances_" + split + ".json", it.value(), labels, err)) return false;
        }
        for (const ImageDoc& d : it.value()) {
            const QString imgDir = o.outDir + "/images/" + split;
            QDir().mkpath(imgDir);
            const QString dst = imgDir + "/" + QFileInfo(d.path).fileName();
            if (o.copyImages) { QFile::remove(dst); QFile::copy(d.path, dst); }
            if (o.format != "coco") {
                const QString lbl = o.outDir + "/labels/" + split + "/" + QFileInfo(d.path).completeBaseName() + "." + fi->ext;
                if (!writeLabels(o.format, lbl, d, labels, err)) return false;
            }
            if (progress && !progress(++done, total)) { if (err) *err = "Cancelled"; return false; }
        }
    }
    QFile cls(o.outDir + "/classes.txt");
    if (cls.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        cls.write((labels.names.join('\n') + '\n').toUtf8());

    if (o.format.startsWith("yolo")) {
        QFile y(o.outDir + "/data.yaml");
        if (!y.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) { if (err) *err = y.errorString(); return false; }
        QString s = "path: " + QDir(o.outDir).absolutePath() + "\ntrain: images/train\n";
        s += splits.contains("val") ? "val: images/val\n" : "val: images/train\n";
        if (splits.contains("test")) s += "test: images/test\n";
        if (o.format == "yolo-cuboid") s += "kpt_shape: [8, 3]\n";
        s += "names:\n";
        for (int i = 0; i < labels.names.size(); ++i) s += QString("  %1: %2\n").arg(i).arg(labels.names[i]);
        y.write(s.toUtf8());
    }
    return true;
}


Project::Usage Project::classUsage(int classId) {
    Usage u;
    for (const QString& img : images) {
        if (!hasLabels(img)) continue;
        ImageDoc d;
        if (!loadDoc(img, d)) continue;
        int n = 0;
        for (const Annotation& a : d.items) n += a.classId == classId;
        if (n) { ++u.images; u.annotations += n; }
    }
    return u;
}

bool Project::removeClass(int from, int to, QString* err) {
    if (from < 0 || from >= labels.names.size() || to == from || to >= labels.names.size()) {
        if (err) *err = "Invalid class";
        return false;
    }
    // Load everything while names and ids still agree, rewrite afterwards.
    QVector<ImageDoc> docs;
    for (const QString& img : images) {
        if (!hasLabels(img)) continue;
        ImageDoc d;
        if (loadDoc(img, d)) docs << d;
    }
    auto shift = [&](int id) { return id > from ? id - 1 : id; };
    for (ImageDoc& d : docs) {
        QVector<Annotation> kept;
        for (Annotation a : d.items) {
            if (a.classId == from) {
                if (to < 0) continue;
                a.classId = to;
            }
            a.classId = shift(a.classId);
            kept << a;
        }
        d.items = kept;
    }
    labels.names.removeAt(from);
    for (const ImageDoc& d : docs) if (!saveDoc(d, err)) return false;
    saveMeta();
    return true;
}

int Project::importCoco(const QString& file, bool replaceExisting, QString* err) {
    QVector<ImageDoc> coco;
    if (!readCoco(file, coco, labels, err)) return -1;
    QMap<QString, QString> byName;
    for (const QString& p : images) byName[QFileInfo(p).fileName()] = p;
    int matched = 0;
    for (const ImageDoc& c : coco) {
        const QString path = byName.value(QFileInfo(c.path).fileName());
        if (path.isEmpty()) continue;
        ImageDoc d;
        if (!loadDoc(path, d)) continue;
        if (replaceExisting) d.items.clear();
        d.items += c.items;
        if (!saveDoc(d, err)) return -1;
        ++matched;
    }
    saveMeta();
    return matched;
}

}  // namespace lablee
