#include "Validator.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPolygonF>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>

#include "core/FileUtil.h"
#include "formats/Formats.h"

namespace lablee {

QString severityName(Severity s) {
    switch (s) {
        case Severity::Info: return "info";
        case Severity::Warning: return "warning";
        case Severity::Error: return "error";
    }
    return {};
}

int ValidationReport::count(Severity s) const {
    int n = 0;
    for (const Issue& i : issues) n += i.severity == s;
    return n;
}

QMap<QString, int> ValidationReport::byCode() const {
    QMap<QString, int> m;
    for (const Issue& i : issues) m[i.code]++;
    return m;
}

// ---------------------------------------------------------------- geometry helpers

static double polyArea(const QVector<QPointF>& p) {
    double s = 0;
    for (int i = 0; i < p.size(); ++i) s += p[i].x() * p[(i + 1) % p.size()].y() - p[(i + 1) % p.size()].x() * p[i].y();
    return std::abs(s) * 0.5;
}

static double iouOf(const Annotation& a, const Annotation& b) {
    const QRectF ra = a.bounds(), rb = b.bounds();
    const QRectF inter = ra.intersected(rb);
    if (inter.width() <= 0 || inter.height() <= 0) return 0;
    if (a.type == ShapeType::Box && b.type == ShapeType::Box) {
        const double i = inter.width() * inter.height();
        return i / (ra.width() * ra.height() + rb.width() * rb.height() - i);
    }
    const double aa = a.area(), ab = b.area();
    if (aa <= 0 || ab <= 0) return 0;
    const QPolygonF pi = QPolygonF(a.outline()).intersected(QPolygonF(b.outline()));
    QVector<QPointF> pts;
    for (const QPointF& q : pi) pts << q;
    const double i = pts.size() >= 3 ? polyArea(pts) : 0;
    return i / (aa + ab - i);
}

static int orient(const QPointF& a, const QPointF& b, const QPointF& c) {
    const double v = (b.x() - a.x()) * (c.y() - a.y()) - (b.y() - a.y()) * (c.x() - a.x());
    return v > 1e-9 ? 1 : (v < -1e-9 ? -1 : 0);
}

static bool selfIntersects(const QVector<QPointF>& p) {
    const int n = p.size();
    if (n < 4 || n > 500) return false;
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j) {
            if (j == i + 1 || (i == 0 && j == n - 1)) continue;  // adjacent edges share a vertex
            const QPointF a = p[i], b = p[(i + 1) % n], c = p[j], d = p[(j + 1) % n];
            if (orient(a, b, c) != orient(a, b, d) && orient(c, d, a) != orient(c, d, b)) return true;
        }
    return false;
}

static bool finitePoints(const Annotation& a) {
    for (const QPointF& p : a.pts) if (!std::isfinite(p.x()) || !std::isfinite(p.y())) return false;
    return true;
}

static bool degenerate(const Annotation& a, double minSize, QString* why) {
    if (a.pts.isEmpty()) { *why = "no points"; return true; }
    if (!finitePoints(a)) { *why = "non-finite coordinate"; return true; }
    switch (a.type) {
        case ShapeType::Box: {
            const QRectF b = a.bounds();
            if (b.width() < minSize || b.height() < minSize) { *why = QString("box %1 x %2 px is smaller than %3 px").arg(b.width(), 0, 'f', 1).arg(b.height(), 0, 'f', 1).arg(minSize); return true; }
            return false;
        }
        case ShapeType::OrientedBox: {
            const Obb o = a.obb();
            if (a.pts.size() != 4 || o.w < minSize || o.h < minSize) { *why = "oriented box has a side shorter than the minimum"; return true; }
            return false;
        }
        case ShapeType::Polygon: {
            QVector<QPointF> distinct;
            for (const QPointF& p : a.pts) {
                bool dup = false;
                for (const QPointF& q : distinct) dup |= std::abs(p.x() - q.x()) < 1e-6 && std::abs(p.y() - q.y()) < 1e-6;
                if (!dup) distinct << p;
            }
            if (distinct.size() < 3) { *why = QString("polygon has %1 distinct points").arg(distinct.size()); return true; }
            // A self-intersecting outline has no meaningful signed area; it is reported separately as a warning.
            if (!selfIntersects(a.pts) && polyArea(a.pts) < minSize * minSize) { *why = "polygon area is under one pixel"; return true; }
            return false;
        }
        case ShapeType::Cuboid: {
            if (a.pts.size() != 8) { *why = "cuboid needs 8 points"; return true; }
            if (polyArea(a.pts.mid(0, 4)) < minSize * minSize || polyArea(a.pts.mid(4, 4)) < minSize * minSize) { *why = "cuboid face has no area"; return true; }
            return false;
        }
    }
    return false;
}

static bool outside(const Annotation& a, QSize sz, double tol) {
    for (const QPointF& p : a.pts)
        if (p.x() < -tol || p.y() < -tol || p.x() > sz.width() + tol || p.y() > sz.height() + tol) return true;
    return false;
}

// ---------------------------------------------------------------- raw label file linting

struct LintOut {
    QVector<Issue>* issues;
    QString image, file;
    void add(Severity s, const QString& code, const QString& msg, int line = 0, int index = -1) const {
        Issue i;
        i.severity = s; i.code = code; i.image = image; i.file = file; i.line = line; i.index = index; i.message = msg;
        issues->push_back(i);
    }
};

static void lintYolo(const QString& fmt, const QString& file, QSize sz, int classCount, double tolNorm, const LintOut& out, QMap<int, int>* perClass) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) { out.add(Severity::Error, "file-corrupt", "cannot read the file"); return; }
    const QByteArray raw = f.readAll();
    int ln = 0;
    for (const QByteArray& lineBytes : raw.split('\n')) {
        ++ln;
        const QStringList t = QString::fromUtf8(lineBytes).simplified().split(' ', Qt::SkipEmptyParts);
        if (t.isEmpty()) continue;
        bool ok = false;
        const int cls = t[0].toInt(&ok);
        if (!ok || cls < 0) { out.add(Severity::Error, "label-line-invalid", "class id is not a non-negative integer", ln); continue; }
        int expected = 0;
        bool sizeOk = true;
        if (fmt == "yolo") { expected = 5; sizeOk = t.size() == 5; }
        else if (fmt == "yolo-obb") { expected = 9; sizeOk = t.size() == 9; }
        else if (fmt == "yolo-cuboid") { expected = 29; sizeOk = t.size() == 29; }
        else { expected = 7; sizeOk = t.size() >= 7 && t.size() % 2 == 1; }
        if (!sizeOk) { out.add(Severity::Error, "label-line-invalid", QString("expected %1%2 values, found %3").arg(expected).arg(fmt == "yolo-seg" ? " or more (odd count)" : "").arg(t.size()), ln); continue; }
        QVector<double> v;
        bool numeric = true;
        for (int i = 1; i < t.size(); ++i) {
            bool k = false;
            const double d = t[i].toDouble(&k);
            if (!k || !std::isfinite(d)) numeric = false;
            v << d;
        }
        if (!numeric) { out.add(Severity::Error, "label-line-invalid", "a value is not a finite number", ln); continue; }
        if (perClass) (*perClass)[cls]++;
        if (classCount > 0 && cls >= classCount) out.add(Severity::Error, "class-invalid", QString("class id %1 but only %2 classes are defined").arg(cls).arg(classCount), ln);
        bool bad = false;
        if (fmt == "yolo") {
            if (v[2] <= 0 || v[3] <= 0) { out.add(Severity::Error, "degenerate", "box with zero width or height", ln); continue; }
            bad = v[0] - v[2] / 2 < -tolNorm || v[1] - v[3] / 2 < -tolNorm || v[0] + v[2] / 2 > 1 + tolNorm || v[1] + v[3] / 2 > 1 + tolNorm;
        } else if (fmt == "yolo-cuboid") {
            for (int i = 0; i < 4; ++i) bad |= v[i] < -tolNorm || v[i] > 1 + tolNorm;
            for (int k = 0; k < 8; ++k) bad |= v[4 + k * 3] < -tolNorm || v[4 + k * 3] > 1 + tolNorm || v[5 + k * 3] < -tolNorm || v[5 + k * 3] > 1 + tolNorm;
        } else {
            for (double d : v) bad |= d < -tolNorm || d > 1 + tolNorm;
        }
        if (bad) out.add(Severity::Error, "coord-out", "coordinates fall outside the normalized range 0 to 1", ln);
        Q_UNUSED(sz);
    }
}

static void lintDota(const QString& file, QSize sz, const QStringList& names, double tolPx, const LintOut& out) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) { out.add(Severity::Error, "file-corrupt", "cannot read the file"); return; }
    int ln = 0;
    for (const QByteArray& lineBytes : f.readAll().split('\n')) {
        ++ln;
        const QStringList t = QString::fromUtf8(lineBytes).simplified().split(' ', Qt::SkipEmptyParts);
        if (t.isEmpty() || t[0].startsWith("imagesource") || t[0].startsWith("gsd")) continue;
        if (t.size() < 9) { out.add(Severity::Error, "label-line-invalid", QString("expected at least 9 fields, found %1").arg(t.size()), ln); continue; }
        bool numeric = true, bad = false;
        for (int i = 0; i < 8; ++i) {
            bool k = false;
            const double d = t[i].toDouble(&k);
            numeric &= k && std::isfinite(d);
            if (k) bad |= (i % 2 == 0) ? (d < -tolPx || d > sz.width() + tolPx) : (d < -tolPx || d > sz.height() + tolPx);
        }
        if (!numeric) { out.add(Severity::Error, "label-line-invalid", "a corner coordinate is not a number", ln); continue; }
        if (bad) out.add(Severity::Error, "coord-out", "corner falls outside the image", ln);
        if (!names.isEmpty()) {
            bool known = false;
            for (const QString& n : names) known |= QString(n).replace(' ', '_') == t[8];
            if (!known) out.add(Severity::Error, "class-invalid", QString("unknown class '%1'").arg(t[8]), ln);
        }
    }
}

static void lintVoc(const QString& file, QSize sz, const QStringList& names, double tolPx, const LintOut& out) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) { out.add(Severity::Error, "file-corrupt", "cannot read the file"); return; }
    QXmlStreamReader r(&f);
    int obj = -1;
    QString name;
    bool hasBox = false;
    double v[4] = {0, 0, 0, 0};
    int have = 0;
    auto finishObject = [&] {
        if (obj < 0) return;
        if (name.isEmpty() || !hasBox) { out.add(Severity::Error, "label-line-invalid", "object without name or bounding box", 0, obj); return; }
        if (!names.isEmpty() && !names.contains(name)) out.add(Severity::Error, "class-invalid", QString("unknown class '%1'").arg(name), 0, obj);
        if (have == 4) {
            if (v[2] <= v[0] || v[3] <= v[1]) out.add(Severity::Error, "degenerate", "bounding box with no area", 0, obj);
            if (v[0] < -tolPx || v[1] < -tolPx || v[2] > sz.width() + tolPx || v[3] > sz.height() + tolPx) out.add(Severity::Error, "coord-out", "bounding box falls outside the image", 0, obj);
        }
    };
    bool inBox = false;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const QString tag = r.name().toString();
            if (tag == "object") { obj++; name.clear(); hasBox = false; have = 0; }
            else if (tag == "name" && obj >= 0) name = r.readElementText();
            else if (tag == "bndbox") { hasBox = true; inBox = true; }
            else if ((tag == "robndbox" || tag == "polygon" || tag == "cuboid") && obj >= 0) hasBox = true;
            else if (inBox) {
                const int idx = tag == "xmin" ? 0 : tag == "ymin" ? 1 : tag == "xmax" ? 2 : tag == "ymax" ? 3 : -1;
                if (idx >= 0) { bool ok = false; v[idx] = r.readElementText().toDouble(&ok); if (ok) ++have; }
            }
        } else if (r.isEndElement()) {
            if (r.name() == QLatin1String("bndbox")) inBox = false;
            if (r.name() == QLatin1String("object")) finishObject();
        }
    }
    if (r.hasError()) out.add(Severity::Error, "file-corrupt", "XML error: " + r.errorString(), int(r.lineNumber()));
}

static void lintNative(const QString& file, const QStringList& names, const LintOut& out) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) { out.add(Severity::Error, "file-corrupt", "cannot read the file"); return; }
    QJsonParseError pe;
    const QJsonDocument jd = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!jd.isObject() || !jd.object()["objects"].isArray()) { out.add(Severity::Error, "file-corrupt", "not a Lablee JSON file: " + pe.errorString()); return; }
    int idx = -1;
    for (const QJsonValue& v : jd.object()["objects"].toArray()) {
        ++idx;
        const QJsonObject o = v.toObject();
        bool ok = false;
        const ShapeType t = shapeFromId(o["type"].toString(), &ok);
        const int n = o["points"].toArray().size();
        if (!ok) { out.add(Severity::Error, "label-line-invalid", "unknown shape type '" + o["type"].toString() + "'", 0, idx); continue; }
        const bool countOk = t == ShapeType::Box ? n == 2 : t == ShapeType::OrientedBox ? n == 4 : t == ShapeType::Cuboid ? n == 8 : n >= 3;
        if (!countOk) out.add(Severity::Error, "label-line-invalid", QString("%1 with %2 points").arg(o["type"].toString()).arg(n), 0, idx);
        if (!names.isEmpty() && !names.contains(o["class"].toString())) out.add(Severity::Error, "class-invalid", "unknown class '" + o["class"].toString() + "'", 0, idx);
    }
}

static void lintFile(const QString& fmt, const QString& file, const QString& image, QSize sz, const QStringList& names, const ValidateOptions& o,
                     QVector<Issue>* issues, QMap<int, int>* perClass = nullptr) {
    const LintOut out{issues, image, file};
    const double tolNorm = 1e-3 + o.tolerancePx / std::max(1, std::max(sz.width(), sz.height()));
    if (fmt.startsWith("yolo")) lintYolo(fmt, file, sz, o.classes ? int(names.size()) : 0, tolNorm, out, perClass);
    else if (fmt == "dota") lintDota(file, sz, o.classes ? names : QStringList(), o.tolerancePx, out);
    else if (fmt == "voc") lintVoc(file, sz, o.classes ? names : QStringList(), o.tolerancePx, out);
    else if (fmt == "lablee") lintNative(file, o.classes ? names : QStringList(), out);
}

// ---------------------------------------------------------------- annotation level checks

// `lintCodes` holds the codes the raw file lint already reported for this image, so a problem is not listed twice.
static void checkAnnotations(const ImageDoc& d, const QString& image, int classCount, const ValidateOptions& o, const QSet<QString>& lintCodes, QVector<Issue>* issues) {
    auto add = [&](Severity s, const QString& code, int idx, const QString& msg, bool fixable) {
        Issue i;
        i.severity = s; i.code = code; i.image = image; i.index = idx; i.message = msg; i.fixable = fixable;
        issues->push_back(i);
    };
    QVector<bool> bad(d.items.size(), false);
    for (int i = 0; i < d.items.size(); ++i) {
        const Annotation& a = d.items[i];
        QString why;
        if (o.degenerate && degenerate(a, o.minSizePx, &why)) { bad[i] = true; if (!lintCodes.contains("degenerate")) add(Severity::Error, "degenerate", i, why, true); continue; }
        if (o.degenerate && a.type == ShapeType::Polygon && selfIntersects(a.pts)) add(Severity::Warning, "degenerate", i, "self-intersecting polygon", false);
        if (o.classes && !lintCodes.contains("class-invalid") && (a.classId < 0 || a.classId >= classCount)) add(Severity::Error, "class-invalid", i, QString("class id %1 is not defined").arg(a.classId), false);
        if (o.coordinates && !lintCodes.contains("coord-out") && outside(a, d.size, o.tolerancePx)) {
            const bool fix = a.type == ShapeType::Box || a.type == ShapeType::Polygon;
            add(Severity::Error, "coord-out", i, fix ? "extends outside the image" : "extends outside the image (rotated shapes cannot be clamped without distortion)", fix);
        }
    }
    if (o.duplicates && d.items.size() <= 2000) {
        QVector<bool> dupOf(d.items.size(), false);
        for (int i = 0; i < d.items.size(); ++i) {
            if (bad[i] || dupOf[i]) continue;
            for (int j = i + 1; j < d.items.size(); ++j) {
                if (bad[j] || dupOf[j]) continue;
                if (iouOf(d.items[i], d.items[j]) < o.duplicateIou) continue;
                if (d.items[i].classId == d.items[j].classId) {
                    dupOf[j] = true;
                    add(Severity::Warning, "duplicate", j, QString("duplicates annotation %1 (same class, IoU >= %2)").arg(i + 1).arg(o.duplicateIou), true);
                } else {
                    add(Severity::Warning, "class-conflict", j, QString("same shape as annotation %1 with a different class").arg(i + 1), false);
                }
            }
        }
    }
}

// ---------------------------------------------------------------- project validation

ValidationReport validateProject(Project& p, const ValidateOptions& o, const ProgressFn& progress) {
    ValidationReport rep;
    const int total = p.images.size();
    QSet<QString> baseNames;
    for (const QString& img : p.images) baseNames << QFileInfo(img).completeBaseName();

    for (int i = 0; i < total; ++i) {
        if (progress && !progress(i, total)) { rep.cancelled = true; return rep; }
        const QString img = p.images[i];
        const QSize sz = QImageReader(img).size();
        auto note = [&](Severity s, const QString& code, const QString& msg, const QString& file = QString()) {
            Issue is;
            is.severity = s; is.code = code; is.image = img; is.file = file; is.message = msg;
            rep.issues.push_back(is);
        };
        ++rep.images;
        if (o.files && !sz.isValid()) { note(Severity::Error, "image-unreadable", "the image cannot be read or its format is unsupported"); continue; }

        QStringList have, missing;
        for (const QString& f : p.formats) {
            const FormatInfo* fi = formatInfo(f);
            if (!fi || !fi->perImage) continue;
            (QFileInfo::exists(p.labelPath(f, img)) ? have : missing) << f;
        }
        const bool sideExists = p.sidecar && QFileInfo::exists(p.sidecarPath(img));
        if (have.isEmpty() && !sideExists) {
            if (o.pairs && o.reportUnlabeled) note(Severity::Info, "pair-missing-label", "no label file (valid as a background image)");
            continue;
        }
        ++rep.labeledImages;
        if (o.pairs && !have.isEmpty() && !missing.isEmpty())
            for (const QString& f : missing) note(Severity::Warning, "pair-partial", "the " + f + " file is missing while other formats exist", p.labelPath(f, img));

        // Load the canonical document first. Exports derived from a valid sidecar are covered by the hash check
        // (label-external-edit); linting them would only repeat the sidecar's findings. Without a sidecar the
        // export files are the source of truth and are linted directly.
        LabelSet probe = p.labels;
        probe.extendOnRead = false;
        ImageDoc d;
        LoadInfo li;
        if (!p.loadDocWith(probe, img, d, &li)) continue;
        const int before = rep.issues.size();
        if (o.files) {
            if (li.source == "sidecar") {
                lintFile("lablee", p.sidecarPath(img), img, sz, p.labels.names, o, &rep.issues);
                for (const QString& f : li.externallyModified) lintFile(f, p.labelPath(f, img), img, sz, p.labels.names, o, &rep.issues);
            } else {
                for (const QString& f : have) lintFile(f, p.labelPath(f, img), img, sz, p.labels.names, o, &rep.issues);
                if (sideExists) lintFile("lablee", p.sidecarPath(img), img, sz, p.labels.names, o, &rep.issues);  // unreadable sidecar: say why
            }
            if (li.imageChanged) note(Severity::Warning, "image-changed", "the image differs from the one these labels were made on");
            for (const QString& f : li.externallyModified) note(Severity::Warning, "label-external-edit", "the " + f + " file changed outside Lablee since the last save", p.labelPath(f, img));
        }
        QSet<QString> lintCodes;
        for (int k = before; k < rep.issues.size(); ++k) lintCodes << rep.issues[k].code;
        rep.annotations += d.items.size();
        checkAnnotations(d, img, p.labels.names.size(), o, lintCodes, &rep.issues);
    }

    if (o.pairs) {
        QStringList dirs;
        for (const QString& f : p.formats) if (formatInfo(f) && formatInfo(f)->perImage) dirs << f;
        for (const QString& f : dirs) {
            const QString ext = formatInfo(f)->ext;
            for (const QString& name : QDir(p.outDir + "/" + f).entryList({"*." + ext}, QDir::Files)) {
                if (baseNames.contains(QFileInfo(name).completeBaseName())) continue;
                Issue is;
                is.severity = Severity::Warning; is.code = "pair-orphan-label"; is.file = p.outDir + "/" + f + "/" + name; is.message = "label file without a matching image";
                rep.issues.push_back(is);
            }
        }
        if (p.sidecar) {
            for (const QString& name : QDir(p.outDir + "/.lablee").entryList({"*.json"}, QDir::Files)) {
                if (name == "project.json" || baseNames.contains(QFileInfo(name).completeBaseName())) continue;
                Issue is;
                is.severity = Severity::Warning; is.code = "pair-orphan-label"; is.file = p.outDir + "/.lablee/" + name; is.message = "sidecar without a matching image";
                rep.issues.push_back(is);
            }
        }
    }
    if (progress) progress(total, total);
    rep.summary << QString("%1 images, %2 with labels, %3 annotations").arg(rep.images).arg(rep.labeledImages).arg(rep.annotations);
    return rep;
}

// ---------------------------------------------------------------- fixes

FixResult fixProject(Project& p, const QStringList& imagesIn, const FixOptions& o, const ProgressFn& progress) {
    FixResult res;
    QStringList images = imagesIn;
    if (images.isEmpty()) for (const QString& img : p.images) if (p.hasLabels(img)) images << img;
    const bool wasExtending = p.labels.extendOnRead;
    p.labels.extendOnRead = false;
    struct Restore { Project& p; bool v; ~Restore() { p.labels.extendOnRead = v; } } restore{p, wasExtending};
    for (int n = 0; n < images.size(); ++n) {
        if (progress && !progress(n, images.size())) { res.error = "Cancelled"; return res; }
        ImageDoc d;
        if (!p.loadDoc(images[n], d)) continue;
        bool changed = false;
        if (o.removeDegenerate) {
            QVector<Annotation> kept;
            for (const Annotation& a : d.items) {
                QString why;
                if (degenerate(a, o.minSizePx, &why)) { ++res.removedDegenerate; changed = true; } else kept << a;
            }
            d.items = kept;
        }
        if (o.clamp) {
            for (Annotation& a : d.items)
                if ((a.type == ShapeType::Box || a.type == ShapeType::Polygon) && outside(a, d.size, o.tolerancePx)) {
                    a.clampTo(QRectF(0, 0, d.size.width(), d.size.height()));
                    ++res.clamped;
                    changed = true;
                }
        }
        if (o.removeDuplicates && d.items.size() <= 2000) {
            QVector<bool> drop(d.items.size(), false);
            for (int i = 0; i < d.items.size(); ++i) {
                if (drop[i]) continue;
                for (int j = i + 1; j < d.items.size(); ++j)
                    if (!drop[j] && d.items[i].classId == d.items[j].classId && iouOf(d.items[i], d.items[j]) >= o.duplicateIou) drop[j] = true;
            }
            QVector<Annotation> kept;
            for (int i = 0; i < d.items.size(); ++i) { if (drop[i]) { ++res.removedDuplicates; changed = true; } else kept << d.items[i]; }
            d.items = kept;
        }
        if (changed) {
            QString err;
            if (!p.saveDoc(d, &err)) { res.error = err; return res; }
            ++res.images;
        }
    }
    return res;
}

// ---------------------------------------------------------------- dataset (split) validation

static QStringList listImageFiles(const QString& dir) {
    QStringList out;
    for (const QString& n : QDir(dir).entryList(Project::imageFilters(), QDir::Files, QDir::Name)) out << dir + "/" + n;
    return out;
}

static QStringList classNamesOf(const QString& root) {
    QStringList names;
    QFile y(root + "/data.yaml");
    if (y.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString text = QString::fromUtf8(y.readAll());
        static const QRegularExpression inline_(R"(^names:\s*\[(.*)\]\s*$)", QRegularExpression::MultilineOption);
        static const QRegularExpression item(R"(^\s+(\d+):\s*(.+?)\s*$)", QRegularExpression::MultilineOption);
        const auto mi = inline_.match(text);
        if (mi.hasMatch()) {
            for (const QString& s : mi.captured(1).split(',', Qt::SkipEmptyParts)) names << s.trimmed().remove('\'').remove('"');
            return names;
        }
        const int at = text.indexOf("names:");
        if (at >= 0) {
            QMap<int, QString> m;
            auto it = item.globalMatch(text.mid(at));
            while (it.hasNext()) { const auto mm = it.next(); m[mm.captured(1).toInt()] = mm.captured(2); }
            for (auto k = m.begin(); k != m.end(); ++k) names << k.value();
            if (!names.isEmpty()) return names;
        }
    }
    QFile c(root + "/classes.txt");
    if (c.open(QIODevice::ReadOnly | QIODevice::Text))
        for (const QByteArray& l : c.readAll().split('\n')) if (!l.trimmed().isEmpty()) names << QString::fromUtf8(l).trimmed();
    return names;
}

ValidationReport validateDataset(const QString& root, const QString& fmt, const ProgressFn& progress) {
    ValidationReport rep;
    const FormatInfo* fi = formatInfo(fmt);
    if (!fi) { Issue i; i.severity = Severity::Error; i.code = "file-corrupt"; i.message = "unknown format " + fmt; rep.issues << i; return rep; }
    const QStringList names = classNamesOf(root);
    ValidateOptions vo;
    auto note = [&](Severity s, const QString& code, const QString& msg, const QString& file = QString()) {
        Issue i;
        i.severity = s; i.code = code; i.file = file; i.image = file; i.message = msg;
        rep.issues.push_back(i);
    };

    QStringList splits;
    const QString imagesRoot = root + "/images";
    for (const QString& d : QDir(imagesRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) splits << d;
    const bool flat = splits.isEmpty();
    if (flat) splits << "";
    if (!QFileInfo(imagesRoot).isDir()) { note(Severity::Error, "split-missing-image", "no images/ folder in " + root); return rep; }

    struct SplitStat { int images = 0, annotations = 0; QMap<int, int> perClass; };
    QMap<QString, SplitStat> stats;
    QMap<QByteArray, QStringList> byHash;  // content hash -> "split/file"
    QMap<QString, QStringList> byName;     // base file name -> splits
    int totalImages = 0;
    for (const QString& s : splits) totalImages += listImageFiles(flat ? imagesRoot : imagesRoot + "/" + s).size();
    int done = 0;

    for (const QString& s : splits) {
        const QString imgDir = flat ? imagesRoot : imagesRoot + "/" + s;
        const QString split = flat ? "all" : s;
        const QStringList imgs = listImageFiles(imgDir);
        SplitStat& st = stats[split];
        QSet<QString> baseNames;
        QMap<QString, QSet<QString>> cocoFiles;

        if (fmt == "coco") {
            const QString jf = root + "/annotations/instances_" + s + ".json";
            QFile f(jf);
            if (!f.open(QIODevice::ReadOnly)) { note(Severity::Error, "split-missing-label", "annotation file missing for split " + split, jf); }
            else {
                QJsonParseError pe;
                const QJsonDocument jd = QJsonDocument::fromJson(f.readAll(), &pe);
                if (!jd.isObject()) note(Severity::Error, "file-corrupt", "invalid JSON: " + pe.errorString(), jf);
                else {
                    QSet<int> catIds;
                    for (const QJsonValue& c : jd.object()["categories"].toArray()) catIds << c.toObject()["id"].toInt();
                    QSet<int> imgIds;
                    for (const QJsonValue& v : jd.object()["images"].toArray()) {
                        const QJsonObject o = v.toObject();
                        imgIds << o["id"].toInt();
                        baseNames << QFileInfo(o["file_name"].toString()).completeBaseName();
                        if (!QFileInfo::exists(imgDir + "/" + o["file_name"].toString())) note(Severity::Error, "split-missing-image", "listed in the annotation file but not on disk: " + o["file_name"].toString(), jf);
                    }
                    for (const QJsonValue& v : jd.object()["annotations"].toArray()) {
                        const QJsonObject o = v.toObject();
                        ++st.annotations;
                        if (!imgIds.contains(o["image_id"].toInt())) note(Severity::Error, "split-orphan-label", QString("annotation %1 refers to unknown image id %2").arg(o["id"].toInt()).arg(o["image_id"].toInt()), jf);
                        if (!catIds.contains(o["category_id"].toInt())) note(Severity::Error, "class-invalid", QString("annotation %1 has unknown category %2").arg(o["id"].toInt()).arg(o["category_id"].toInt()), jf);
                        else st.perClass[o["category_id"].toInt()]++;
                        const QJsonArray bb = o["bbox"].toArray();
                        if (bb.size() != 4 || bb[2].toDouble() <= 0 || bb[3].toDouble() <= 0) note(Severity::Error, "degenerate", QString("annotation %1 has an empty or malformed bbox").arg(o["id"].toInt()), jf);
                    }
                    for (const QString& im : imgs) if (!baseNames.contains(QFileInfo(im).completeBaseName())) note(Severity::Warning, "split-missing-label", "image is not listed in the annotation file", im);
                }
            }
        }

        const QString lblDir = flat ? root + "/labels" : root + "/labels/" + s;
        for (const QString& im : imgs) {
            if (progress && !progress(done++, totalImages)) { rep.cancelled = true; return rep; }
            ++st.images;
            ++rep.images;
            const QString base = QFileInfo(im).completeBaseName();
            byName[QFileInfo(im).fileName()] << split;
            const QByteArray h = sha256HexOfFile(im);
            if (h.isEmpty()) { note(Severity::Error, "image-unreadable", "cannot read the image", im); continue; }
            byHash[h] << split + "/" + QFileInfo(im).fileName();
            const QSize sz = QImageReader(im).size();
            if (!sz.isValid()) { note(Severity::Error, "image-unreadable", "unsupported or corrupted image", im); continue; }
            if (fmt == "coco") continue;
            baseNames << base;
            const QString lf = lblDir + "/" + base + "." + fi->ext;
            if (!QFileInfo::exists(lf)) { note(Severity::Warning, "split-missing-label", "no label file (trainers treat it as a background image)", im); continue; }
            ++rep.labeledImages;
            QMap<int, int> pc;
            const int before = rep.issues.size();
            lintFile(fmt, lf, im, sz, names, vo, &rep.issues, &pc);
            for (int k = before; k < rep.issues.size(); ++k) rep.issues[k].image = im;
            for (auto it = pc.begin(); it != pc.end(); ++it) { st.perClass[it.key()] += it.value(); st.annotations += it.value(); rep.annotations += it.value(); }
        }
        if (fmt != "coco") {
            for (const QString& n : QDir(lblDir).entryList({"*." + fi->ext}, QDir::Files))
                if (!baseNames.contains(QFileInfo(n).completeBaseName())) note(Severity::Warning, "split-orphan-label", "label file without an image in split " + split, lblDir + "/" + n);
        }
    }

    // leakage and name collisions across splits
    for (auto it = byHash.begin(); it != byHash.end(); ++it) {
        QSet<QString> sp;
        for (const QString& e : it.value()) sp << e.section('/', 0, 0);
        if (sp.size() > 1) note(Severity::Error, "split-leak", "identical image content in several splits: " + it.value().join(", "));
        else if (it.value().size() > 1) note(Severity::Info, "split-duplicate-image", "identical images inside one split: " + it.value().join(", "));
    }
    for (auto it = byName.begin(); it != byName.end(); ++it)
        if (QSet<QString>(it.value().begin(), it.value().end()).size() > 1) note(Severity::Warning, "split-name-collision", "the file name '" + it.key() + "' exists in several splits");

    // statistics, empty splits, class coverage and imbalance
    int allImages = 0;
    QMap<int, int> classTotal;
    for (auto it = stats.begin(); it != stats.end(); ++it) { allImages += it->images; for (auto c = it->perClass.begin(); c != it->perClass.end(); ++c) classTotal[c.key()] += c.value(); }
    for (auto it = stats.begin(); it != stats.end(); ++it) {
        rep.summary << QString("%1: %2 images (%3%), %4 annotations").arg(it.key()).arg(it->images).arg(allImages ? 100.0 * it->images / allImages : 0.0, 0, 'f', 1).arg(it->annotations);
        if (it->images == 0) note(Severity::Warning, "split-empty", "split '" + it.key() + "' has no images");
    }
    auto className = [&](int id) { return (id >= 0 && id < names.size()) ? names[id] : QString::number(id); };
    if (stats.contains("train")) {
        const SplitStat& tr = stats["train"];
        for (auto it = stats.begin(); it != stats.end(); ++it) {
            if (it.key() == "train") continue;
            for (auto c = classTotal.begin(); c != classTotal.end(); ++c) {
                if (tr.perClass.value(c.key()) > 0 && it->perClass.value(c.key()) == 0 && it->images > 0)
                    note(Severity::Warning, "split-class-missing", "class '" + className(c.key()) + "' appears in train but never in " + it.key());
                if (tr.perClass.value(c.key()) == 0 && it->perClass.value(c.key()) > 0)
                    note(Severity::Warning, "split-class-missing", "class '" + className(c.key()) + "' appears in " + it.key() + " but never in train");
            }
        }
    }
    for (auto it = stats.begin(); it != stats.end(); ++it) {
        if (it->images < 10 || it->annotations == 0) continue;
        const double imageShare = double(it->images) / std::max(1, allImages);
        for (auto c = classTotal.begin(); c != classTotal.end(); ++c) {
            if (c.value() < 30) continue;
            const double share = double(it->perClass.value(c.key())) / c.value();
            if (share > 0 && std::abs(share - imageShare) / imageShare > 0.6)
                note(Severity::Warning, "split-imbalance", QString("class '%1': %2% of its instances are in %3, which holds %4% of the images").arg(className(c.key())).arg(100 * share, 0, 'f', 0).arg(it.key()).arg(100 * imageShare, 0, 'f', 0));
        }
    }
    if (progress) progress(totalImages, totalImages);
    return rep;
}

// ---------------------------------------------------------------- reports

QString reportToText(const ValidationReport& r) {
    QString s;
    for (const QString& l : r.summary) s += l + "\n";
    for (const Issue& i : r.issues) {
        s += QString("%1 %2 %3").arg(severityName(i.severity), -7).arg(i.code, -20).arg(!i.file.isEmpty() ? i.file : i.image);
        if (i.line) s += ":" + QString::number(i.line);
        if (i.index >= 0) s += QString(" [annotation %1]").arg(i.index + 1);
        s += "  " + i.message + "\n";
    }
    s += QString("%1 errors, %2 warnings, %3 notes\n").arg(r.count(Severity::Error)).arg(r.count(Severity::Warning)).arg(r.count(Severity::Info));
    return s;
}

QByteArray reportToJson(const ValidationReport& r) {
    QJsonArray arr;
    for (const Issue& i : r.issues)
        arr.append(QJsonObject{{"severity", severityName(i.severity)}, {"code", i.code}, {"image", i.image}, {"file", i.file}, {"annotation", i.index + 1},
                               {"line", i.line}, {"message", i.message}, {"fixable", i.fixable}});
    QJsonObject o{{"images", r.images}, {"labeled_images", r.labeledImages}, {"annotations", r.annotations},
                  {"errors", r.count(Severity::Error)}, {"warnings", r.count(Severity::Warning)}, {"issues", arr},
                  {"summary", QJsonArray::fromStringList(r.summary)}};
    return QJsonDocument(o).toJson();
}

QByteArray reportToCsv(const ValidationReport& r) {
    auto q = [](QString s) { return "\"" + s.replace('"', "\"\"") + "\""; };
    QString out = "severity,code,image,file,annotation,line,message\n";
    for (const Issue& i : r.issues)
        out += QString("%1,%2,%3,%4,%5,%6,%7\n").arg(severityName(i.severity), i.code, q(i.image), q(i.file)).arg(i.index + 1).arg(i.line).arg(q(i.message));
    return out.toUtf8();
}

}  // namespace lablee
