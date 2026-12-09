#include "Formats.h"

#include "core/FileUtil.h"
#include "formats/Rle.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <algorithm>

namespace lablee {

const QList<FormatInfo>& allFormats() {
    static const QList<FormatInfo> f = {
        {"yolo", "YOLO (detection)", "txt", true, {Task::Detect, Task::DetectSegment}},
        {"yolo-seg", "YOLO segmentation", "txt", true, {Task::Segment, Task::DetectSegment}},
        {"yolo-obb", "YOLO oriented boxes (OBB)", "txt", true, {Task::Oriented}},
        {"yolo-cuboid", "YOLO pose (8 projected cuboid keypoints)", "txt", true, {Task::Detect3D}},
        {"voc", "Pascal VOC XML", "xml", true, allTasks()},
        {"dota", "DOTA (oriented, pixel coords)", "txt", true, {Task::Oriented}},
        {"coco", "COCO JSON (dataset export)", "json", false, allTasks()},
        {"lablee", "Lablee JSON (lossless)", "json", true, allTasks()},
    };
    return f;
}

const FormatInfo* formatInfo(const QString& id) {
    for (const FormatInfo& f : allFormats()) if (f.id == id) return &f;
    return nullptr;
}

QList<FormatInfo> formatsForTask(Task t) {
    QList<FormatInfo> out;
    for (const FormatInfo& f : allFormats()) if (f.tasks.contains(t)) out << f;
    return out;
}

QStringList defaultFormats(Task t) {
    switch (t) {
        case Task::Detect: return {"yolo"};
        case Task::Detect3D: return {"yolo-cuboid"};
        case Task::Oriented: return {"yolo-obb"};
        case Task::Segment: return {"yolo-seg"};
        case Task::DetectSegment: return {"yolo-seg", "yolo"};
    }
    return {};
}

static bool fail(QString* err, const QString& msg) {
    if (err) *err = msg;
    return false;
}

static QString num(double v) { return QString::number(v, 'f', 6); }
static QString pix(double v) { return QString::number(v, 'f', 2); }

// ---------------------------------------------------------------- YOLO family

static QString yoloText(const QString& fmt, const ImageDoc& d) {
    const double W = std::max(1, d.size.width()), H = std::max(1, d.size.height());
    auto nx = [&](double x) { return num(std::clamp(x / W, 0.0, 1.0)); };
    auto ny = [&](double y) { return num(std::clamp(y / H, 0.0, 1.0)); };
    QString out;
    for (const Annotation& a : d.items) {
        QStringList t;
        if (fmt == "yolo") {
            const QRectF b = a.bounds();
            t << QString::number(a.classId) << nx(b.center().x()) << ny(b.center().y())
              << num(std::clamp(b.width() / W, 0.0, 1.0)) << num(std::clamp(b.height() / H, 0.0, 1.0));
        } else if (fmt == "yolo-obb") {
            t << QString::number(a.classId);
            for (const QPointF& p : a.corners()) t << nx(p.x()) << ny(p.y());
        } else if (fmt == "yolo-seg") {
            t << QString::number(a.classId);
            for (const QPointF& p : a.outline()) t << nx(p.x()) << ny(p.y());
        } else if (fmt == "yolo-cuboid") {
            if (a.type != ShapeType::Cuboid || a.pts.size() != 8) continue;
            const QRectF b = a.bounds();
            t << QString::number(a.classId) << nx(b.center().x()) << ny(b.center().y())
              << num(std::clamp(b.width() / W, 0.0, 1.0)) << num(std::clamp(b.height() / H, 0.0, 1.0));
            for (const QPointF& p : a.pts) t << nx(p.x()) << ny(p.y()) << "2";
        }
        out += t.join(' ') + '\n';
    }
    return out;
}

static bool yoloRead(const QString& fmt, const QString& file, ImageDoc& d, LabelSet& ls, QString* err) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return fail(err, f.errorString());
    const double W = d.size.width(), H = d.size.height();
    d.items.clear();
    while (!f.atEnd()) {
        const QStringList t = QString::fromUtf8(f.readLine()).simplified().split(' ', Qt::SkipEmptyParts);
        if (t.size() < 5) continue;
        bool ok = false;
        const int cls = t[0].toInt(&ok);
        if (!ok) continue;
        if (cls < 0) continue;
        QVector<double> v;
        bool numeric = true;
        for (int i = 1; i < t.size(); ++i) {
            bool k = false;
            const double d = t[i].toDouble(&k);
            numeric &= k && std::isfinite(d);
            v << d;
        }
        if (!numeric) continue;  // malformed line: skipped here, reported by the validator
        if (ls.extendOnRead) while (ls.names.size() <= cls) ls.names << QStringLiteral("class_%1").arg(ls.names.size());
        auto P = [&](int i) { return QPointF(v[i] * W, v[i + 1] * H); };
        if (fmt == "yolo" && v.size() == 4) {
            d.items << Annotation::box(cls, QRectF(QPointF((v[0] - v[2] / 2) * W, (v[1] - v[3] / 2) * H),
                                                   QSizeF(v[2] * W, v[3] * H)));
        } else if (fmt == "yolo-obb" && v.size() == 8) {
            Annotation a; a.type = ShapeType::OrientedBox; a.classId = cls;
            for (int i = 0; i < 8; i += 2) a.pts << P(i);
            d.items << a;
        } else if (fmt == "yolo-seg" && v.size() >= 6 && v.size() % 2 == 0) {
            QVector<QPointF> p;
            for (int i = 0; i + 1 < v.size(); i += 2) p << P(i);
            d.items << Annotation::polygon(cls, p);
        } else if (fmt == "yolo-cuboid" && v.size() == 4 + 8 * 3) {
            QVector<QPointF> p;
            for (int i = 0; i < 8; ++i) p << P(4 + i * 3);
            d.items << Annotation::cuboid(cls, p);
        }
    }
    return true;
}

// ---------------------------------------------------------------- DOTA

static QString dotaText(const ImageDoc& d, const LabelSet& ls) {
    QString out;
    for (const Annotation& a : d.items) {
        QStringList t;
        for (const QPointF& p : a.corners()) t << pix(p.x()) << pix(p.y());
        QString name = ls.name(a.classId);
        name.replace(' ', '_');
        t << name << (a.difficult ? "1" : "0");
        out += t.join(' ') + '\n';
    }
    return out;
}

static bool dotaRead(const QString& file, ImageDoc& d, LabelSet& ls, QString* err) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return fail(err, f.errorString());
    d.items.clear();
    while (!f.atEnd()) {
        const QStringList t = QString::fromUtf8(f.readLine()).simplified().split(' ', Qt::SkipEmptyParts);
        if (t.size() < 9) continue;  // skips "imagesource:" / "gsd:" header lines
        Annotation a; a.type = ShapeType::OrientedBox;
        for (int i = 0; i < 8; i += 2) a.pts << QPointF(t[i].toDouble(), t[i + 1].toDouble());
        a.classId = ls.idFor(t[8]);
        a.difficult = t.size() > 9 && t[9] == "1";
        d.items << a;
    }
    return true;
}

// ---------------------------------------------------------------- Pascal VOC

static void vocWrite(QXmlStreamWriter& w, const ImageDoc& d, const LabelSet& ls) {
    const QFileInfo fi(d.path);
    w.writeStartDocument();
    w.writeStartElement("annotation");
    w.writeTextElement("folder", fi.dir().dirName());
    w.writeTextElement("filename", fi.fileName());
    w.writeTextElement("path", d.path);
    w.writeStartElement("source"); w.writeTextElement("database", "Lablee"); w.writeEndElement();
    w.writeStartElement("size");
    w.writeTextElement("width", QString::number(d.size.width()));
    w.writeTextElement("height", QString::number(d.size.height()));
    w.writeTextElement("depth", "3");
    w.writeEndElement();
    bool seg = false;
    for (const Annotation& a : d.items) seg |= a.type == ShapeType::Polygon;
    w.writeTextElement("segmented", seg ? "1" : "0");
    for (const Annotation& a : d.items) {
        w.writeStartElement("object");
        w.writeTextElement("name", ls.name(a.classId));
        w.writeTextElement("pose", "Unspecified");
        w.writeTextElement("truncated", "0");
        w.writeTextElement("difficult", a.difficult ? "1" : "0");
        const QRectF b = a.bounds();
        w.writeStartElement("bndbox");
        w.writeTextElement("xmin", QString::number(qRound(b.left())));
        w.writeTextElement("ymin", QString::number(qRound(b.top())));
        w.writeTextElement("xmax", QString::number(qRound(b.right())));
        w.writeTextElement("ymax", QString::number(qRound(b.bottom())));
        w.writeEndElement();
        if (a.type == ShapeType::OrientedBox) {  // roLabelImg convention, angle in radians
            const Obb o = a.obb();
            w.writeStartElement("robndbox");
            w.writeTextElement("cx", pix(o.center.x()));
            w.writeTextElement("cy", pix(o.center.y()));
            w.writeTextElement("w", pix(o.w));
            w.writeTextElement("h", pix(o.h));
            w.writeTextElement("angle", num(o.angle));
            w.writeEndElement();
        } else if (a.type == ShapeType::Polygon || a.type == ShapeType::Cuboid) {
            w.writeStartElement(a.type == ShapeType::Polygon ? "polygon" : "cuboid");
            for (int i = 0; i < a.pts.size(); ++i) {
                w.writeTextElement(QString("x%1").arg(i + 1), pix(a.pts[i].x()));
                w.writeTextElement(QString("y%1").arg(i + 1), pix(a.pts[i].y()));
            }
            w.writeEndElement();
        }
        w.writeEndElement();
    }
    w.writeEndElement();
    w.writeEndDocument();
}

static bool vocRead(const QString& file, ImageDoc& d, LabelSet& ls, QString* err) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return fail(err, f.errorString());
    QXmlStreamReader r(&f);
    d.items.clear();
    auto readMap = [&r]() {
        QMap<QString, QString> m;
        while (r.readNextStartElement()) { const QString k = r.name().toString(); m[k] = r.readElementText(); }
        return m;
    };
    while (r.readNextStartElement()) {
        if (r.name() != QLatin1String("annotation")) { r.skipCurrentElement(); continue; }
        while (r.readNextStartElement()) {
            if (r.name() != QLatin1String("object")) { r.skipCurrentElement(); continue; }
            QString name; bool difficult = false;
            QRectF bnd; Annotation extra; bool hasExtra = false;
            while (r.readNextStartElement()) {
                const QString tag = r.name().toString();
                if (tag == "name") name = r.readElementText();
                else if (tag == "difficult") difficult = r.readElementText() == "1";
                else if (tag == "bndbox") {
                    auto m = readMap();
                    bnd = QRectF(QPointF(m["xmin"].toDouble(), m["ymin"].toDouble()),
                                 QPointF(m["xmax"].toDouble(), m["ymax"].toDouble()));
                } else if (tag == "robndbox") {
                    auto m = readMap();
                    extra = Annotation::oriented(0, {QPointF(m["cx"].toDouble(), m["cy"].toDouble()),
                                                     m["w"].toDouble(), m["h"].toDouble(), m["angle"].toDouble()});
                    hasExtra = true;
                } else if (tag == "polygon" || tag == "cuboid") {
                    auto m = readMap();
                    QVector<QPointF> p;
                    for (int i = 1; m.contains(QString("x%1").arg(i)); ++i)
                        p << QPointF(m[QString("x%1").arg(i)].toDouble(), m[QString("y%1").arg(i)].toDouble());
                    extra = tag == "polygon" ? Annotation::polygon(0, p) : Annotation::cuboid(0, p);
                    hasExtra = true;
                } else r.skipCurrentElement();
            }
            Annotation a = hasExtra ? extra : Annotation::box(0, bnd);
            a.classId = ls.idFor(name);
            a.difficult = difficult;
            d.items << a;
        }
        break;  // the root element has been fully consumed
    }
    return !r.hasError() || fail(err, r.errorString());
}

// ---------------------------------------------------------------- Lablee JSON

static QJsonArray ptsJson(const QVector<QPointF>& p) {
    QJsonArray a;
    for (const QPointF& q : p) a.append(QJsonArray{q.x(), q.y()});
    return a;
}

static QByteArray nativeJson(const ImageDoc& d, const LabelSet& ls) {
    QJsonArray objs;
    for (const Annotation& a : d.items) {
        QJsonObject o;
        o["class"] = ls.name(a.classId);
        o["type"] = shapeId(a.type);
        o["points"] = ptsJson(a.pts);
        if (a.difficult) o["difficult"] = true;
        if (a.type == ShapeType::Cuboid) o["geometry"] = "projected-2d";  // image-space corners, not calibrated 3D
        if (a.score >= 0) o["score"] = a.score;
        objs.append(o);
    }
    QJsonObject root;
    root["version"] = 1;
    root["image"] = QFileInfo(d.path).fileName();
    root["width"] = d.size.width();
    root["height"] = d.size.height();
    root["objects"] = objs;
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

static bool nativeRead(const QString& file, ImageDoc& d, LabelSet& ls, QString* err) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return fail(err, f.errorString());
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!doc.isObject()) return fail(err, pe.errorString());
    d.items.clear();
    for (const QJsonValue& v : doc.object()["objects"].toArray()) {
        const QJsonObject o = v.toObject();
        bool ok = false;
        Annotation a;
        a.type = shapeFromId(o["type"].toString(), &ok);
        if (!ok) continue;
        a.classId = ls.idFor(o["class"].toString());
        a.difficult = o["difficult"].toBool();
        a.score = o.contains("score") ? o["score"].toDouble() : -1;
        for (const QJsonValue& p : o["points"].toArray())
            a.pts << QPointF(p.toArray().at(0).toDouble(), p.toArray().at(1).toDouble());
        d.items << a;
    }
    return true;
}

// ---------------------------------------------------------------- dispatch

bool encodeLabels(const QString& fmt, const ImageDoc& doc, const LabelSet& ls, QByteArray* out) {
    if (fmt.startsWith("yolo")) *out = yoloText(fmt, doc).toUtf8();
    else if (fmt == "dota") *out = dotaText(doc, ls).toUtf8();
    else if (fmt == "lablee") *out = nativeJson(doc, ls);
    else if (fmt == "voc") {
        out->clear();
        QXmlStreamWriter w(out);
        w.setAutoFormatting(true);
        vocWrite(w, doc, ls);
    } else return false;
    return true;
}

bool writeLabels(const QString& fmt, const QString& file, const ImageDoc& doc, const LabelSet& ls, QString* err) {
    QByteArray bytes;
    if (!encodeLabels(fmt, doc, ls, &bytes)) return fail(err, "Unknown format: " + fmt);
    return writeFileAtomic(file, bytes, err);
}

bool readLabels(const QString& fmt, const QString& file, ImageDoc& doc, LabelSet& ls, QString* err) {
    if (fmt.startsWith("yolo")) return yoloRead(fmt, file, doc, ls, err);
    if (fmt == "dota") return dotaRead(file, doc, ls, err);
    if (fmt == "voc") return vocRead(file, doc, ls, err);
    if (fmt == "lablee") return nativeRead(file, doc, ls, err);
    return fail(err, "Format cannot be read: " + fmt);
}

bool writeCoco(const QString& file, const QVector<ImageDoc>& docs, const LabelSet& ls, QString* err) {
    QJsonArray images, anns, cats;
    int annId = 1;
    for (int i = 0; i < docs.size(); ++i) {
        const ImageDoc& d = docs[i];
        QJsonObject im;
        im["id"] = i + 1;
        im["file_name"] = QFileInfo(d.path).fileName();
        im["width"] = d.size.width();
        im["height"] = d.size.height();
        images.append(im);
        for (const Annotation& a : d.items) {
            QJsonObject o;
            const QRectF b = a.bounds();
            QJsonArray seg;
            for (const QPointF& p : a.outline()) { seg.append(p.x()); seg.append(p.y()); }
            o["id"] = annId++;
            o["image_id"] = i + 1;
            o["category_id"] = a.classId + 1;
            o["bbox"] = QJsonArray{b.left(), b.top(), b.width(), b.height()};
            o["area"] = a.area();
            o["iscrowd"] = 0;
            o["segmentation"] = QJsonArray{seg};
            if (a.type == ShapeType::OrientedBox) {
                const Obb ob = a.obb();
                o["rbox"] = QJsonArray{ob.center.x(), ob.center.y(), ob.w, ob.h, ob.angle * 180.0 / M_PI};
            } else if (a.type == ShapeType::Cuboid) {
                QJsonArray kp;
                for (const QPointF& p : a.pts) { kp.append(p.x()); kp.append(p.y()); kp.append(2); }
                o["keypoints"] = kp;
                o["num_keypoints"] = a.pts.size();
                o["cuboid_geometry"] = "projected-2d";
            }
            anns.append(o);
        }
    }
    for (int c = 0; c < ls.names.size(); ++c) cats.append(QJsonObject{{"id", c + 1}, {"name", ls.names[c]}});
    QJsonObject root{{"info", QJsonObject{{"description", "Exported by Lablee"}}},
                     {"images", images}, {"annotations", anns}, {"categories", cats}};
    return writeFileAtomic(file, QJsonDocument(root).toJson(QJsonDocument::Compact), err);
}


bool readCoco(const QString& file, QVector<ImageDoc>& out, LabelSet& ls, QString* err) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return fail(err, f.errorString());
    QJsonParseError pe;
    const QJsonDocument jd = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!jd.isObject()) return fail(err, "Not a COCO JSON file: " + pe.errorString());
    const QJsonObject root = jd.object();
    if (!root.contains("images") || !root.contains("annotations")) return fail(err, "Missing images or annotations");

    QList<QJsonObject> cats;
    for (const QJsonValue& v : root["categories"].toArray()) cats << v.toObject();
    std::sort(cats.begin(), cats.end(), [](const QJsonObject& a, const QJsonObject& b) { return a["id"].toInt() < b["id"].toInt(); });
    QMap<int, int> catToClass;
    for (const QJsonObject& c : cats) catToClass[c["id"].toInt()] = ls.idFor(c["name"].toString());

    out.clear();
    QMap<int, int> imgIndex;
    for (const QJsonValue& v : root["images"].toArray()) {
        const QJsonObject o = v.toObject();
        ImageDoc d;
        d.path = o["file_name"].toString();
        d.size = QSize(o["width"].toInt(), o["height"].toInt());
        imgIndex[o["id"].toInt()] = out.size();
        out << d;
    }
    auto closeTo = [](double a, double b) { return std::abs(a - b) < 0.75; };
    for (const QJsonValue& v : root["annotations"].toArray()) {
        const QJsonObject o = v.toObject();
        if (!imgIndex.contains(o["image_id"].toInt()) || !catToClass.contains(o["category_id"].toInt())) continue;
        ImageDoc& d = out[imgIndex[o["image_id"].toInt()]];
        const int cls = catToClass[o["category_id"].toInt()];
        const QJsonArray bb = o["bbox"].toArray();
        const QRectF bbox(bb.at(0).toDouble(), bb.at(1).toDouble(), bb.at(2).toDouble(), bb.at(3).toDouble());
        const double score = o.contains("score") ? o["score"].toDouble() : -1;
        auto push = [&](Annotation a) { a.classId = cls; a.score = score; d.items << a; };

        if (o.contains("rbox") && o["rbox"].toArray().size() == 5) {
            const QJsonArray r = o["rbox"].toArray();
            push(Annotation::oriented(cls, {QPointF(r[0].toDouble(), r[1].toDouble()), r[2].toDouble(), r[3].toDouble(), r[4].toDouble() * M_PI / 180.0}));
        } else if (o["keypoints"].toArray().size() == 24) {
            const QJsonArray k = o["keypoints"].toArray();
            QVector<QPointF> p;
            for (int i = 0; i < 8; ++i) p << QPointF(k[i * 3].toDouble(), k[i * 3 + 1].toDouble());
            push(Annotation::cuboid(cls, p));
        } else if (o["segmentation"].isObject() && o["segmentation"].toObject().contains("counts")) {
            // RLE mask (crowd regions and many instance segmentation exports): decode and keep every blob as a polygon.
            int mw = 0, mh = 0;
            QByteArray mask;
            bool any = false;
            if (decodeCocoRle(o["segmentation"].toObject(), &mw, &mh, &mask)) {
                for (const QPolygonF& poly : maskToPolygons(mask, mw, mh, 1.0, 4)) {
                    QVector<QPointF> pts;
                    for (const QPointF& q : poly) pts << q;
                    push(Annotation::polygon(cls, pts));
                    any = true;
                }
            }
            if (!any && bbox.width() > 0 && bbox.height() > 0) push(Annotation::box(cls, bbox));
        } else if (o["segmentation"].isArray() && !o["segmentation"].toArray().isEmpty()
                   && o["segmentation"].toArray().at(0).isArray()) {
            bool any = false;
            for (const QJsonValue& partV : o["segmentation"].toArray()) {
                const QJsonArray part = partV.toArray();
                if (part.size() < 6) continue;
                QVector<QPointF> p;
                for (int i = 0; i + 1 < part.size(); i += 2) p << QPointF(part[i].toDouble(), part[i + 1].toDouble());
                // A 4 point polygon equal to the bbox is how box-only annotations are exported: keep it a box.
                Annotation a = Annotation::polygon(cls, p);
                const QRectF b = a.bounds();
                const bool isBox = p.size() == 4 && closeTo(b.left(), bbox.left()) && closeTo(b.top(), bbox.top()) &&
                                   closeTo(b.width(), bbox.width()) && closeTo(b.height(), bbox.height()) && closeTo(a.area(), b.width() * b.height());
                push(isBox ? Annotation::box(cls, bbox) : a);
                any = true;
            }
            if (!any) push(Annotation::box(cls, bbox));
        } else {
            push(Annotation::box(cls, bbox));  // bbox only, or RLE segmentation (not decoded)
        }
    }
    return true;
}

}  // namespace lablee
