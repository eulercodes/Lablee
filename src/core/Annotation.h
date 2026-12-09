#pragma once
#include <QColor>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>
#include <cmath>

namespace lablee {

enum class ShapeType { Box, OrientedBox, Polygon, Cuboid };
enum class Task { Detect, Detect3D, Oriented, Segment, DetectSegment };

QString taskTitle(Task t);
QString taskId(Task t);
Task taskFromId(const QString& id, Task fallback = Task::Detect);
QList<Task> allTasks();
QList<ShapeType> shapesForTask(Task t);
QString shapeId(ShapeType t);
ShapeType shapeFromId(const QString& id, bool* ok = nullptr);

// Oriented box parameters. Angle is in radians, measured from +x towards +y (image space).
struct Obb {
    QPointF center;
    double w = 0, h = 0, angle = 0;
};

// All coordinates are image pixels.
//  Box:         pts[0], pts[1] are opposite corners
//  OrientedBox: 4 corners (TL, TR, BR, BL in the box's own frame)
//  Polygon:     N >= 3 vertices
//  Cuboid:      8 points: front face TL, TR, BR, BL, then back face in the same order
struct Annotation {
    ShapeType type = ShapeType::Box;
    int classId = 0;
    bool difficult = false;
    double score = -1;  // model confidence for auto-labeled shapes, -1 for manual ones
    QVector<QPointF> pts;

    static Annotation box(int cls, const QRectF& r);
    static Annotation oriented(int cls, const Obb& o);
    static Annotation polygon(int cls, const QVector<QPointF>& p);
    static Annotation cuboid(int cls, const QVector<QPointF>& p8);

    QRectF bounds() const;
    QVector<QPointF> corners() const;  // 4 corners; axis-aligned bounds for non Box/Oriented types
    QVector<QPointF> outline() const;  // closed outline for any type (cuboid: convex hull)
    bool contains(const QPointF& p) const;
    double area() const;
    void translate(const QPointF& d, const QRectF& limit);
    void clampTo(const QRectF& r);
    Obb obb() const;
    void setObb(const Obb& o);
};

struct LabelSet {
    QStringList names;
    // When false, YOLO class ids beyond names.size() are kept as-is instead of inventing placeholder classes.
    // Validation and batch fixes turn this off so out-of-range ids stay visible instead of being absorbed.
    bool extendOnRead = true;
    int idFor(const QString& n, bool create = true) {
        int i = names.indexOf(n);
        if (i < 0 && create) { names << n; i = names.size() - 1; }
        return i;
    }
    QString name(int i) const {
        return (i >= 0 && i < names.size()) ? names[i] : QStringLiteral("class_%1").arg(i);
    }
    QColor color(int i) const {
        return QColor::fromHsvF(std::fmod(i * 0.61803398875, 1.0), 0.55, 0.9);
    }
};

struct ImageDoc {
    QString path;
    QSize size;
    QVector<Annotation> items;
    int revision = 0;  // sidecar revision this document was loaded from; used to detect concurrent writers
};

}  // namespace lablee
