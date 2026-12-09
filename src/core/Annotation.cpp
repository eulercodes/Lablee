#include "Annotation.h"

#include <QPolygonF>
#include <algorithm>

namespace lablee {

QString taskTitle(Task t) {
    switch (t) {
        case Task::Detect: return QStringLiteral("Object detection");
        case Task::Detect3D: return QStringLiteral("3D object detection (projected cuboid)");
        case Task::Oriented: return QStringLiteral("Oriented object detection");
        case Task::Segment: return QStringLiteral("Instance segmentation");
        case Task::DetectSegment: return QStringLiteral("Detection + segmentation");
    }
    return {};
}
QString taskId(Task t) {
    switch (t) {
        case Task::Detect: return QStringLiteral("detect");
        case Task::Detect3D: return QStringLiteral("detect3d");
        case Task::Oriented: return QStringLiteral("obb");
        case Task::Segment: return QStringLiteral("segment");
        case Task::DetectSegment: return QStringLiteral("detect_segment");
    }
    return {};
}
QList<Task> allTasks() {
    return {Task::Detect, Task::Detect3D, Task::Oriented, Task::Segment, Task::DetectSegment};
}
Task taskFromId(const QString& id, Task fallback) {
    for (Task t : allTasks()) if (taskId(t) == id) return t;
    return fallback;
}
QList<ShapeType> shapesForTask(Task t) {
    switch (t) {
        case Task::Detect: return {ShapeType::Box};
        case Task::Detect3D: return {ShapeType::Cuboid};
        case Task::Oriented: return {ShapeType::OrientedBox};
        case Task::Segment: return {ShapeType::Polygon};
        case Task::DetectSegment: return {ShapeType::Polygon, ShapeType::Box};
    }
    return {};
}
QString shapeId(ShapeType t) {
    switch (t) {
        case ShapeType::Box: return QStringLiteral("box");
        case ShapeType::OrientedBox: return QStringLiteral("obb");
        case ShapeType::Polygon: return QStringLiteral("polygon");
        case ShapeType::Cuboid: return QStringLiteral("cuboid");
    }
    return {};
}
ShapeType shapeFromId(const QString& id, bool* ok) {
    for (ShapeType s : {ShapeType::Box, ShapeType::OrientedBox, ShapeType::Polygon, ShapeType::Cuboid})
        if (shapeId(s) == id) { if (ok) *ok = true; return s; }
    if (ok) *ok = false;
    return ShapeType::Box;
}

// Andrew's monotone chain.
static QVector<QPointF> convexHull(QVector<QPointF> p) {
    if (p.size() < 3) return p;
    std::sort(p.begin(), p.end(), [](const QPointF& a, const QPointF& b) {
        return a.x() < b.x() || (a.x() == b.x() && a.y() < b.y());
    });
    auto cross = [](const QPointF& o, const QPointF& a, const QPointF& b) {
        return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
    };
    QVector<QPointF> h(2 * p.size());
    int k = 0;
    for (int i = 0; i < p.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], p[i]) <= 0) --k;
        h[k++] = p[i];
    }
    for (int i = p.size() - 2, t = k + 1; i >= 0; --i) {
        while (k >= t && cross(h[k - 2], h[k - 1], p[i]) <= 0) --k;
        h[k++] = p[i];
    }
    h.resize(k - 1);
    return h;
}

Annotation Annotation::box(int cls, const QRectF& r) {
    Annotation a; a.type = ShapeType::Box; a.classId = cls;
    a.pts = {r.topLeft(), r.bottomRight()};
    return a;
}
Annotation Annotation::oriented(int cls, const Obb& o) {
    Annotation a; a.type = ShapeType::OrientedBox; a.classId = cls;
    a.pts.resize(4);
    a.setObb(o);
    return a;
}
Annotation Annotation::polygon(int cls, const QVector<QPointF>& p) {
    Annotation a; a.type = ShapeType::Polygon; a.classId = cls; a.pts = p;
    return a;
}
Annotation Annotation::cuboid(int cls, const QVector<QPointF>& p8) {
    Annotation a; a.type = ShapeType::Cuboid; a.classId = cls; a.pts = p8;
    return a;
}

QRectF Annotation::bounds() const {
    if (pts.isEmpty()) return {};
    if (type == ShapeType::Box && pts.size() >= 2) return QRectF(pts[0], pts[1]).normalized();
    double x0 = pts[0].x(), x1 = x0, y0 = pts[0].y(), y1 = y0;
    for (const QPointF& p : pts) {
        x0 = std::min(x0, p.x()); x1 = std::max(x1, p.x());
        y0 = std::min(y0, p.y()); y1 = std::max(y1, p.y());
    }
    return QRectF(QPointF(x0, y0), QPointF(x1, y1));
}

QVector<QPointF> Annotation::corners() const {
    if (type == ShapeType::OrientedBox && pts.size() == 4) return pts;
    const QRectF b = bounds();
    return {b.topLeft(), b.topRight(), b.bottomRight(), b.bottomLeft()};
}

QVector<QPointF> Annotation::outline() const {
    switch (type) {
        case ShapeType::Box:
        case ShapeType::OrientedBox: return corners();
        case ShapeType::Polygon: return pts;
        case ShapeType::Cuboid: return convexHull(pts);
    }
    return pts;
}

bool Annotation::contains(const QPointF& p) const {
    return QPolygonF(outline()).containsPoint(p, Qt::OddEvenFill);
}

double Annotation::area() const {
    const QVector<QPointF> o = outline();
    double s = 0;
    for (int i = 0; i < o.size(); ++i) {
        const QPointF& a = o[i];
        const QPointF& b = o[(i + 1) % o.size()];
        s += a.x() * b.y() - b.x() * a.y();
    }
    return std::abs(s) * 0.5;
}

void Annotation::translate(const QPointF& d, const QRectF& limit) {
    const QRectF b = bounds();
    const double dx = std::clamp(d.x(), limit.left() - b.left(), limit.right() - b.right());
    const double dy = std::clamp(d.y(), limit.top() - b.top(), limit.bottom() - b.bottom());
    for (QPointF& p : pts) p += QPointF(dx, dy);
}

void Annotation::clampTo(const QRectF& r) {
    for (QPointF& p : pts)
        p = QPointF(std::clamp(p.x(), r.left(), r.right()), std::clamp(p.y(), r.top(), r.bottom()));
}

Obb Annotation::obb() const {
    Obb o;
    if (pts.size() != 4) return o;
    const QPointF e1 = pts[1] - pts[0], e2 = pts[3] - pts[0];
    o.center = (pts[0] + pts[1] + pts[2] + pts[3]) / 4.0;
    o.w = std::hypot(e1.x(), e1.y());
    o.h = std::hypot(e2.x(), e2.y());
    o.angle = std::atan2(e1.y(), e1.x());
    return o;
}

void Annotation::setObb(const Obb& o) {
    const double c = std::cos(o.angle), s = std::sin(o.angle);
    const QPointF local[4] = {{-o.w / 2, -o.h / 2}, {o.w / 2, -o.h / 2}, {o.w / 2, o.h / 2}, {-o.w / 2, o.h / 2}};
    pts.resize(4);
    for (int i = 0; i < 4; ++i)
        pts[i] = o.center + QPointF(local[i].x() * c - local[i].y() * s, local[i].x() * s + local[i].y() * c);
}

}  // namespace lablee
