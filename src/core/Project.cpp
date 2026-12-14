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

#include <QCryptographicHash>
#include <QDateTime>

#include "core/FileUtil.h"
#include "formats/Formats.h"

namespace lablee {

QStringList Project::imageFilters() {
    QStringList f;
    for (const QByteArray& b : QImageReader::supportedImageFormats()) f << "*." + QString::fromLatin1(b).toLower();
    return f;
}

QString Project::metaPath() const { return outDir + "/.lablee/project.json"; }

QString LabelLocator::sidecarPath(const QString& image) const {
    return outDir + "/.lablee/" + QFileInfo(image).completeBaseName() + ".json";
}

QString LabelLocator::labelPath(const QString& fmt, const QString& image) const {
    const FormatInfo* fi = formatInfo(fmt);
    const QString base = QFileInfo(image).completeBaseName() + "." + (fi ? fi->ext : "txt");
    return outDir + "/" + fmt + "/" + base;  // one folder per format: yolo, yolo-seg, voc ... never collide
}

LabelStatus LabelLocator::status(const QString& image, bool countObjects) const {
    LabelStatus st;
    if (sidecar && QFileInfo::exists(sidecarPath(image))) {
        st.hasFiles = true;
        if (!countObjects) return st;
        QFile f(sidecarPath(image));
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument jd = QJsonDocument::fromJson(f.readAll());
            if (jd.isObject() && jd.object()["objects"].isArray()) { st.count = jd.object()["objects"].toArray().size(); return st; }
        }
        // unreadable sidecar: fall through to the exports
    }
    for (const QString& fmt : formats) {
        const FormatInfo* fi = formatInfo(fmt);
        if (!fi || !fi->perImage) continue;
        const QString path = labelPath(fmt, image);
        if (!QFileInfo::exists(path)) continue;
        st.hasFiles = true;
        if (!countObjects) return st;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return st;
        const QByteArray bytes = f.readAll();
        if (fmt == "voc") st.count = bytes.count("<object>");
        else if (fmt == "lablee") st.count = QJsonDocument::fromJson(bytes).object()["objects"].toArray().size();
        else for (const QByteArray& line : bytes.split('\n')) {
            const QByteArray t = line.trimmed();
            if (t.isEmpty() || t.startsWith("imagesource") || t.startsWith("gsd")) continue;
            ++st.count;
        }
        return st;
    }
    return st;
}

QString Project::sidecarPath(const QString& image) const { return locator().sidecarPath(image); }

QString Project::labelPath(const QString& fmt, const QString& image) const { return locator().labelPath(fmt, image); }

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
    QJsonObject fm = {};
    QMap<QString, QStringList> all = formatsByTask_;
    all[taskId(task)] = formats;
    for (auto it = all.begin(); it != all.end(); ++it) fm[it.key()] = QJsonArray::fromStringList(it.value());
    QJsonObject o{{"version", 1}, {"task", taskId(task)}, {"sidecar", sidecar},
                  {"classes", QJsonArray::fromStringList(labels.names)}, {"formats", fm}};
    writeFileAtomic(metaPath(), QJsonDocument(o).toJson());
    if (!labels.names.isEmpty()) writeFileAtomic(outDir + "/classes.txt", (labels.names.join('\n') + '\n').toUtf8());
}

bool Project::hasLabels(const QString& image) const {
    if (sidecar && QFileInfo::exists(sidecarPath(image))) return true;
    for (const QString& f : formats) if (QFileInfo::exists(labelPath(f, image))) return true;
    return false;
}

bool Project::loadDoc(const QString& image, ImageDoc& doc, LoadInfo* info, const QString& preferFormat) {
    return loadDocWith(labels, image, doc, info, preferFormat);
}

static QJsonObject readJsonObject(const QString& path, bool* ok) {
    QFile f(path);
    *ok = false;
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonDocument jd = QJsonDocument::fromJson(f.readAll());
    if (!jd.isObject()) return {};
    *ok = true;
    return jd.object();
}

bool Project::loadDocWith(LabelSet& ls, const QString& image, ImageDoc& doc, LoadInfo* infoOut, const QString& preferFormat) const {
    LoadInfo local;
    LoadInfo& info = infoOut ? *infoOut : local;
    info = LoadInfo();
    QImageReader r(image);
    r.setAutoTransform(true);
    doc = ImageDoc();
    doc.path = image;
    doc.size = r.size();
    if (!doc.size.isValid()) return false;

    if (sidecar && QFileInfo::exists(sidecarPath(image))) {
        bool ok = false;
        const QJsonObject side = readJsonObject(sidecarPath(image), &ok);
        if (ok && side.contains("objects") && readLabels("lablee", sidecarPath(image), doc, ls)) {
            info.source = "sidecar";
            doc.revision = side["revision"].toInt(0);
            if ((side.contains("width") && side["width"].toInt() != doc.size.width()) ||
                (side.contains("height") && side["height"].toInt() != doc.size.height()) ||
                (side.contains("image_bytes") && qint64(side["image_bytes"].toDouble()) != QFileInfo(image).size())) {
                info.imageChanged = true;
                info.warnings << "The image differs from the one these labels were made on";
            }
            const QJsonObject exports = side["exports"].toObject();
            for (const QString& fmt : exports.keys()) {
                const FormatInfo* fi = formatInfo(fmt);
                if (!fi || !fi->perImage) continue;
                const QString path = outDir + "/" + exports[fmt].toObject()["file"].toString();
                if (!QFileInfo::exists(path)) continue;
                if (sha256HexOfFile(path) != exports[fmt].toObject()["sha256"].toString().toLatin1()) info.externallyModified << fmt;
            }
            if (!preferFormat.isEmpty() && info.externallyModified.contains(preferFormat)) {
                ImageDoc ext = doc;
                if (readLabels(preferFormat, outDir + "/" + exports[preferFormat].toObject()["file"].toString(), ext, ls)) {
                    doc.items = ext.items;
                    info.source = preferFormat;
                }
            }
            return true;
        }
        info.sidecarCorrupt = true;
        info.warnings << "The Lablee sidecar is unreadable; falling back to the exported label files";
    }
    // No usable sidecar: take the first enabled format that has a file, in the order the formats are listed.
    int found = 0;
    for (const QString& f : formats) {
        const FormatInfo* fi = formatInfo(f);
        if (!fi || !fi->perImage || !QFileInfo::exists(labelPath(f, image))) continue;
        if (++found == 1) {
            if (!readLabels(f, labelPath(f, image), doc, ls)) { info.warnings << "Cannot read " + labelPath(f, image); return true; }
            info.source = f;
        }
    }
    if (found > 1) info.warnings << "Several label files exist and no sidecar records which is current; using " + info.source;
    return true;
}

int Project::diskRevision(const QString& image) const {
    if (!sidecar || !QFileInfo::exists(sidecarPath(image))) return -1;
    bool ok = false;
    const QJsonObject o = readJsonObject(sidecarPath(image), &ok);
    return ok ? o["revision"].toInt(0) : -1;
}

SaveStatus Project::saveDocChecked(ImageDoc& doc, QString* err, bool force) {
    const int diskRev = diskRevision(doc.path);
    if (sidecar && !force && diskRev >= 0 && diskRev != doc.revision) {
        if (err) *err = QString("These labels were saved by another session (revision %1, yours is based on %2)").arg(diskRev).arg(doc.revision);
        return SaveStatus::Conflict;
    }
    QMap<QString, QByteArray> payload;
    for (const QString& f : formats) {
        const FormatInfo* fi = formatInfo(f);
        if (!fi || !fi->perImage) continue;
        QByteArray bytes;
        if (!encodeLabels(f, doc, labels, &bytes)) { if (err) *err = "Unknown format " + f; return SaveStatus::Error; }
        payload[f] = bytes;
    }
    int newRevision = doc.revision;
    if (sidecar) {
        QByteArray nativeBytes;
        encodeLabels("lablee", doc, labels, &nativeBytes);
        QJsonObject o = QJsonDocument::fromJson(nativeBytes).object();
        newRevision = std::max(diskRev, doc.revision) + 1;
        QJsonObject exports;
        for (auto it = payload.begin(); it != payload.end(); ++it) {
            const QString rel = it.key() + "/" + QFileInfo(labelPath(it.key(), doc.path)).fileName();
            exports[it.key()] = QJsonObject{{"file", rel}, {"sha256", QString::fromLatin1(sha256Hex(it.value()))}};
        }
        o["version"] = 2;
        o["revision"] = newRevision;
        o["saved_at"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        o["writer"] = "Lablee";
        o["task"] = taskId(task);
        o["image_bytes"] = double(QFileInfo(doc.path).size());
        o["calibrated_3d"] = false;  // cuboids are projected image coordinates, see README
        o["exports"] = exports;
        // The sidecar is written first: it is the canonical record and the commit marker for the exports.
        if (!writeFileAtomic(sidecarPath(doc.path), QJsonDocument(o).toJson(), err)) return SaveStatus::Error;
        doc.revision = newRevision;
    }
    for (auto it = payload.begin(); it != payload.end(); ++it)
        if (!writeFileAtomic(labelPath(it.key(), doc.path), it.value(), err)) return SaveStatus::Error;
    saveMeta();
    return SaveStatus::Ok;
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
    writeFileAtomic(o.outDir + "/classes.txt", (labels.names.join('\n') + '\n').toUtf8());

    if (o.format.startsWith("yolo")) {
        QString s = "path: " + QDir(o.outDir).absolutePath() + "\ntrain: images/train\n";
        s += splits.contains("val") ? "val: images/val\n" : "val: images/train\n";
        if (splits.contains("test")) s += "test: images/test\n";
        if (o.format == "yolo-cuboid") s += "kpt_shape: [8, 3]\n";
        s += "names:\n";
        for (int i = 0; i < labels.names.size(); ++i) s += QString("  %1: %2\n").arg(i).arg(labels.names[i]);
        if (!writeFileAtomic(o.outDir + "/data.yaml", s.toUtf8(), err)) return false;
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

bool Project::removeClass(int from, int to, QString* err, const std::function<bool(int, int)>& progress) {
    if (from < 0 || from >= labels.names.size() || to == from || to >= labels.names.size()) {
        if (err) *err = "Invalid class";
        return false;
    }
    // Load everything while names and ids still agree, rewrite afterwards.
    QVector<ImageDoc> docs;
    int n = 0;
    for (const QString& img : images) {
        if (progress && !progress(n++, int(images.size()) * 2)) { if (err) *err = "Cancelled"; return false; }  // nothing written yet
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
    int w = 0;
    for (ImageDoc& d : docs) {
        if (!saveDoc(d, err)) return false;
        if (progress) progress(int(images.size()) + w++, int(images.size()) * 2);  // past the point of no return: not cancellable
    }
    saveMeta();
    return true;
}

int Project::importCoco(const QString& file, bool replaceExisting, QString* err, const std::function<bool(int, int)>& progress) {
    QVector<ImageDoc> coco;
    if (!readCoco(file, coco, labels, err)) return -1;
    QMap<QString, QString> byName;
    for (const QString& p : images) byName[QFileInfo(p).fileName()] = p;
    int matched = 0, n = 0;
    for (const ImageDoc& c : coco) {
        if (progress && !progress(n++, int(coco.size()))) { saveMeta(); return matched; }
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

bool Project::moveClass(int from, int to, QString* err, const std::function<bool(int, int)>& progress) {
    const int n = int(labels.names.size());
    if (from < 0 || from >= n || to < 0 || to >= n) {
        if (err) *err = "Invalid class position";
        return false;
    }
    if (from == to) return true;
    QVector<int> order(n);
    for (int i = 0; i < n; ++i) order[i] = i;
    const int moved = order.takeAt(from);
    order.insert(to, moved);
    QVector<int> newId(n);  // old class id -> new class id
    for (int k = 0; k < n; ++k) newId[order[k]] = k;

    // Same discipline as removeClass: load everything while names and ids agree, then rewrite.
    QVector<ImageDoc> docs;
    int i = 0;
    for (const QString& img : images) {
        if (progress && !progress(i++, int(images.size()) * 2)) { if (err) *err = "Cancelled"; return false; }  // nothing written yet
        if (!hasLabels(img)) continue;
        ImageDoc d;
        if (loadDoc(img, d)) docs << d;
    }
    for (ImageDoc& d : docs)
        for (Annotation& a : d.items)
            if (a.classId >= 0 && a.classId < n) a.classId = newId[a.classId];
    QStringList reordered;
    for (int k = 0; k < n; ++k) reordered << labels.names[order[k]];
    labels.names = reordered;
    int w = 0;
    for (ImageDoc& d : docs) {
        if (!saveDoc(d, err)) return false;
        if (progress) progress(int(images.size()) + w++, int(images.size()) * 2);  // past the point of no return
    }
    saveMeta();
    return true;
}

}  // namespace lablee
