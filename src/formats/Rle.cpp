#include "Rle.h"

#include <QJsonArray>
#include <QPoint>
#include <QVector>
#include <algorithm>
#include <cmath>

namespace lablee {

// Same variable-length encoding as pycocotools' rleFrString: 6 bits per char, offset 48, bit 5 = continue,
// bit 4 of the last char = sign, runs after the second are deltas against the run two positions back.
static bool parseCompressed(const QByteArray& s, QVector<qint64>* out) {
    const int n = s.size();
    int p = 0;
    out->clear();
    while (p < n) {
        qint64 x = 0;
        int k = 0;
        bool more = true;
        while (more) {
            if (p >= n) return false;
            const int c = int(uchar(s[p])) - 48;
            if (c < 0 || c > 63 || k > 12) return false;
            x |= qint64(c & 0x1f) << (5 * k);
            more = (c & 0x20) != 0;
            ++p;
            ++k;
            if (!more && (c & 0x10)) x |= qint64(-1) << (5 * k);
        }
        if (out->size() > 2) x += (*out)[out->size() - 2];
        out->push_back(x);
    }
    return true;
}

bool decodeCocoRle(const QJsonObject& seg, int* width, int* height, QByteArray* mask, QString* err) {
    auto fail = [&](const QString& m) { if (err) *err = m; return false; };
    const QJsonArray size = seg["size"].toArray();
    if (size.size() != 2) return fail("RLE without size");
    const int h = size[0].toInt(), w = size[1].toInt();
    if (h <= 0 || w <= 0 || qint64(h) * w > 400000000LL) return fail("RLE size out of range");

    QVector<qint64> runs;
    const QJsonValue counts = seg["counts"];
    if (counts.isString()) {
        if (!parseCompressed(counts.toString().toLatin1(), &runs)) return fail("Malformed compressed RLE counts");
    } else if (counts.isArray()) {
        for (const QJsonValue& v : counts.toArray()) runs << qint64(v.toDouble());
    } else {
        return fail("RLE without counts");
    }

    mask->fill(0, w * h);
    char* m = mask->data();
    qint64 pos = 0, total = qint64(w) * h;
    bool on = false;
    for (qint64 run : runs) {
        if (run < 0 || pos + run > total) return fail("RLE runs exceed the mask size");
        if (on) {
            for (qint64 i = pos; i < pos + run; ++i) m[(i % h) * w + (i / h)] = 1;  // column-major to row-major
        }
        pos += run;
        on = !on;
    }
    if (pos != total) return fail("RLE runs do not cover the mask");
    *width = w;
    *height = h;
    return true;
}

// ---------------------------------------------------------------- contour tracing

static QVector<QPointF> rdp(const QVector<QPointF>& pts, int a, int b, double eps2, QVector<bool>& keep) {
    // iterative stack version of Ramer-Douglas-Peucker on the open polyline pts[a..b]
    QVector<QPair<int, int>> stack;
    stack.push_back({a, b});
    while (!stack.isEmpty()) {
        const auto [lo, hi] = stack.takeLast();
        if (hi <= lo + 1) continue;
        const QPointF A = pts[lo], B = pts[hi];
        const QPointF d = B - A;
        const double len2 = d.x() * d.x() + d.y() * d.y();
        double best = -1;
        int idx = -1;
        for (int i = lo + 1; i < hi; ++i) {
            const QPointF v = pts[i] - A;
            double dist2;
            if (len2 < 1e-12) dist2 = v.x() * v.x() + v.y() * v.y();
            else {
                const double cross = v.x() * d.y() - v.y() * d.x();
                dist2 = cross * cross / len2;
            }
            if (dist2 > best) { best = dist2; idx = i; }
        }
        if (best > eps2) {
            keep[idx] = true;
            stack.push_back({lo, idx});
            stack.push_back({idx, hi});
        }
    }
    return {};
}

static QPolygonF simplifyClosed(const QVector<QPointF>& pts, double eps) {
    const int n = pts.size();
    if (n <= 4 || eps <= 0) return QPolygonF(pts);
    int far = 0;
    double best = -1;
    for (int i = 1; i < n; ++i) {
        const QPointF v = pts[i] - pts[0];
        const double d = v.x() * v.x() + v.y() * v.y();
        if (d > best) { best = d; far = i; }
    }
    QVector<bool> keep(n, false);
    keep[0] = keep[far] = true;
    rdp(pts, 0, far, eps * eps, keep);
    QVector<QPointF> second(pts.begin() + far, pts.end());
    second.push_back(pts[0]);
    QVector<bool> keep2(second.size(), false);
    keep2[0] = keep2[second.size() - 1] = true;
    rdp(second, 0, second.size() - 1, eps * eps, keep2);
    QPolygonF out;
    for (int i = 0; i <= far; ++i) if (keep[i]) out << pts[i];
    for (int i = 1; i < second.size() - 1; ++i) if (keep2[i]) out << second[i];
    return out;
}

QVector<QPolygonF> maskToPolygons(const QByteArray& mask, int w, int h, double epsilon, int minPixels) {
    QVector<QPolygonF> result;
    if (mask.size() < qint64(w) * h) return result;
    const uchar* m = reinterpret_cast<const uchar*>(mask.constData());
    auto fg = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && m[y * w + x]; };
    QVector<uchar> seen(w * h, 0);
    QVector<int> queue;

    for (int y0 = 0; y0 < h; ++y0) {
        for (int x0 = 0; x0 < w; ++x0) {
            if (!m[y0 * w + x0] || seen[y0 * w + x0]) continue;
            // flood fill the 8-connected component, counting its pixels
            int count = 0;
            queue.clear();
            queue.push_back(y0 * w + x0);
            seen[y0 * w + x0] = 1;
            for (int qi = 0; qi < queue.size(); ++qi) {
                const int cx = queue[qi] % w, cy = queue[qi] / w;
                ++count;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = cx + dx, ny = cy + dy;
                        if (nx < 0 || ny < 0 || nx >= w || ny >= h || seen[ny * w + nx] || !m[ny * w + nx]) continue;
                        seen[ny * w + nx] = 1;
                        queue.push_back(ny * w + nx);
                    }
            }
            if (count < minPixels) continue;

            // Follow the outer boundary along pixel edges with the interior on the right.
            // Directions: 0 east, 1 south, 2 west, 3 north.
            static const int DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};
            QVector<QPointF> verts;
            QPoint pos(x0, y0);
            const QPoint start = pos;
            verts << QPointF(pos);
            int dir = 0;
            pos += QPoint(1, 0);
            const qint64 cap = 4LL * (w + 1) * (h + 1) + 8;
            qint64 steps = 0;
            while (pos != start && steps++ < cap) {
                const int vx = pos.x(), vy = pos.y();
                bool aheadLeft, aheadRight;
                switch (dir) {
                    case 0: aheadLeft = fg(vx, vy - 1); aheadRight = fg(vx, vy); break;
                    case 1: aheadLeft = fg(vx, vy); aheadRight = fg(vx - 1, vy); break;
                    case 2: aheadLeft = fg(vx - 1, vy); aheadRight = fg(vx - 1, vy - 1); break;
                    default: aheadLeft = fg(vx - 1, vy - 1); aheadRight = fg(vx, vy - 1); break;
                }
                int nd = dir;
                if (aheadLeft) nd = (dir + 3) % 4;       // turn left
                else if (!aheadRight) nd = (dir + 1) % 4;  // turn right
                if (nd != dir) { verts << QPointF(pos); dir = nd; }
                pos += QPoint(DX[dir], DY[dir]);
            }
            if (verts.size() < 3) continue;
            QPolygonF poly = simplifyClosed(verts, epsilon);
            if (poly.size() >= 3) result << poly;
        }
    }
    return result;
}

}  // namespace lablee
