#include "Augment.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPolygonF>
#include <QTransform>
#include <algorithm>
#include <cmath>

#include "core/Project.h"
#include "formats/Formats.h"

namespace lablee {

// ---------------------------------------------------------------- catalog

static AugParam P(const char* key, const char* label, double mn, double mx, double def, int dec = 2) {
    return {key, label, mn, mx, def, dec};
}

const QList<AugSpec>& augCatalog() {
    static const QList<AugSpec> c = {
        {"hflip", "Horizontal flip", "Geometry", "Mirror left to right.", {}},
        {"vflip", "Vertical flip", "Geometry", "Mirror top to bottom.", {}},
        {"rot90", "Rotate 90 / 180 / 270", "Geometry", "Random right-angle rotation (90 and 270 swap width and height).", {}},
        {"rotate", "Rotate (random angle)", "Geometry", "Rotate by a random angle in [-max, max] degrees.", {P("max_deg", "Max degrees", 0, 180, 15, 0)}},
        {"scale", "Scale (zoom in / out)", "Geometry", "Random zoom about the center. Below 1 leaves a gray border.", {P("min", "Min", 0.2, 1, 0.7), P("max", "Max", 1, 3, 1.3)}},
        {"translate", "Translate", "Geometry", "Shift by a random fraction of the image size.", {P("max_frac", "Max fraction", 0, 0.5, 0.1)}},
        {"shear", "Shear", "Geometry", "Random horizontal and vertical shear.", {P("max_deg", "Max degrees", 0, 45, 10, 0)}},
        {"perspective", "Perspective warp", "Geometry", "Move the four corners by a random fraction of the image size.", {P("max_frac", "Max fraction", 0, 0.3, 0.08)}},
        {"random_crop", "Random resized crop", "Geometry", "Crop a random region and resize it back to the original size.", {P("min_frac", "Min side fraction", 0.2, 1, 0.6)}},

        {"brightness", "Brightness", "Color", "Add a random offset.", {P("max", "Max change", 0, 1, 0.25)}},
        {"contrast", "Contrast", "Color", "Scale contrast around mid gray.", {P("max", "Max change", 0, 1, 0.25)}},
        {"saturation", "Saturation", "Color", "Blend each pixel with its gray value.", {P("max", "Max change", 0, 1, 0.35)}},
        {"hue", "Hue shift", "Color", "Rotate hue in YIQ space.", {P("max_deg", "Max degrees", 0, 180, 15, 0)}},
        {"gamma", "Gamma", "Color", "Random gamma curve.", {P("max", "Max log gamma", 0, 1, 0.3)}},
        {"grayscale", "Grayscale", "Color", "Drop color information.", {}},
        {"invert", "Invert colors", "Color", "Negative image.", {}},
        {"solarize", "Solarize", "Color", "Invert pixels above a threshold.", {P("threshold", "Threshold", 0, 255, 128, 0)}},
        {"posterize", "Posterize", "Color", "Reduce bits per channel.", {P("bits", "Bits", 1, 7, 4, 0)}},
        {"equalize", "Histogram equalization", "Color", "Equalize luminance.", {}},
        {"channel_shuffle", "Channel shuffle", "Color", "Random RGB channel permutation.", {}},

        {"fog", "Fog / haze", "Weather and light", "Blend toward light gray.", {P("max", "Max strength", 0, 1, 0.3)}},
        {"vignette", "Vignette", "Weather and light", "Darken the corners.", {P("max", "Max strength", 0, 1, 0.5)}},
        {"random_shadow", "Random shadow", "Weather and light", "Darken one side of a random line.", {P("max", "Max darkness", 0, 1, 0.5)}},

        {"gaussian_noise", "Gaussian noise", "Noise and blur", "Add normal noise.", {P("max_sigma", "Max sigma", 0, 100, 15, 0)}},
        {"salt_pepper", "Salt and pepper noise", "Noise and blur", "Random black and white pixels.", {P("amount", "Max fraction", 0, 0.2, 0.02, 3)}},
        {"gaussian_blur", "Gaussian blur", "Noise and blur", "Separable gaussian blur.", {P("max_sigma", "Max sigma", 0.3, 10, 2, 1)}},
        {"motion_blur", "Motion blur", "Noise and blur", "Linear blur in a random direction.", {P("max_len", "Max length px", 3, 60, 15, 0)}},
        {"sharpen", "Sharpen", "Noise and blur", "Unsharp mask.", {P("max_amount", "Max amount", 0, 3, 1)}},
        {"jpeg", "JPEG compression", "Noise and blur", "Re-encode with a random quality.", {P("min_quality", "Min quality", 1, 95, 40, 0)}},

        {"cutout", "Cutout / random erasing", "Occlusion", "Paint random rectangles with noise or gray.", {P("holes", "Max holes", 1, 20, 5, 0), P("max_size", "Max size fraction", 0.02, 0.5, 0.15)}},

        {"mixup", "MixUp", "Multi-image", "Blend with a second random image, keep both label sets.", {}},
        {"mosaic", "Mosaic", "Multi-image", "Combine four images into one (needs at least 4 labeled images).", {}},
    };
    return c;
}

const AugSpec* augSpec(const QString& id) {
    for (const AugSpec& s : augCatalog()) if (s.id == id) return &s;
    return nullptr;
}

QVector<AugStep> defaultPipeline() {
    QVector<AugStep> out;
    for (const AugSpec& s : augCatalog()) {
        AugStep st;
        st.id = s.id;
        for (const AugParam& p : s.params) st.params[p.key] = p.def;
        out << st;
    }
    return out;
}

QVector<AugStep> presetPipeline(const QString& name) {
    QVector<AugStep> p = defaultPipeline();
    auto on = [&p](const char* id, double prob) {
        for (AugStep& s : p) if (s.id == id) { s.enabled = true; s.prob = prob; }
    };
    on("hflip", 0.5);
    on("brightness", 0.4);
    on("contrast", 0.4);
    if (name == "medium" || name == "heavy") {
        on("rotate", 0.3); on("scale", 0.3); on("saturation", 0.3); on("hue", 0.2);
        on("gaussian_blur", 0.1); on("gaussian_noise", 0.1);
    }
    if (name == "heavy") {
        on("translate", 0.3); on("shear", 0.2); on("perspective", 0.15); on("random_crop", 0.2);
        on("gamma", 0.2); on("fog", 0.1); on("vignette", 0.1); on("random_shadow", 0.15);
        on("motion_blur", 0.1); on("jpeg", 0.15); on("cutout", 0.2); on("mixup", 0.1); on("mosaic", 0.3);
    }
    return p;
}

QByteArray pipelineToJson(const QVector<AugStep>& p) {
    QJsonArray arr;
    for (const AugStep& s : p) {
        QJsonObject o{{"id", s.id}, {"enabled", s.enabled}, {"prob", s.prob}};
        QJsonObject ps;
        for (auto it = s.params.begin(); it != s.params.end(); ++it) ps[it.key()] = it.value();
        o["params"] = ps;
        arr.append(o);
    }
    return QJsonDocument(QJsonObject{{"version", 1}, {"steps", arr}}).toJson(QJsonDocument::Indented);
}

QVector<AugStep> pipelineFromJson(const QByteArray& json) {
    QVector<AugStep> out = defaultPipeline();
    const QJsonArray arr = QJsonDocument::fromJson(json).object()["steps"].toArray();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        for (AugStep& s : out) {
            if (s.id != o["id"].toString()) continue;
            s.enabled = o["enabled"].toBool();
            s.prob = o["prob"].toDouble(s.prob);
            const QJsonObject ps = o["params"].toObject();
            for (const QString& k : ps.keys()) if (s.params.contains(k)) s.params[k] = ps[k].toDouble();
        }
    }
    return out;
}

// ---------------------------------------------------------------- helpers

using Rng = std::mt19937;
static double uni(Rng& r, double a, double b) { return std::uniform_real_distribution<double>(a, b)(r); }
static double norm(Rng& r, double sigma) { return std::normal_distribution<double>(0, sigma)(r); }
static int uniInt(Rng& r, int a, int b) { return std::uniform_int_distribution<int>(a, b)(r); }
static inline int clamp8(double v) { return v < 0 ? 0 : (v > 255 ? 255 : int(v + 0.5)); }
static const QRgb kFill = qRgb(114, 114, 114);

// Maps image p -> dest: dest = T(p). Only pixels inside `region` of the output are written.
static QImage warp(const QImage& src, const QTransform& T, QSize outSize, const QRect& region, QImage base = QImage()) {
    QImage out = base.isNull() ? QImage(outSize, QImage::Format_RGB32) : base;
    if (base.isNull()) out.fill(kFill);
    bool ok = false;
    const QTransform inv = T.inverted(&ok);
    if (!ok) return out;
    const QImage s = src.convertToFormat(QImage::Format_RGB32);
    const int w = s.width(), h = s.height();
    const QRect r = region.intersected(QRect(QPoint(0, 0), outSize));
    for (int y = r.top(); y <= r.bottom(); ++y) {
        QRgb* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = r.left(); x <= r.right(); ++x) {
            const QPointF q = inv.map(QPointF(x + 0.5, y + 0.5)) - QPointF(0.5, 0.5);
            if (q.x() < -0.5 || q.y() < -0.5 || q.x() > w - 0.5 || q.y() > h - 0.5) continue;
            const double fx = std::clamp(q.x(), 0.0, w - 1.0), fy = std::clamp(q.y(), 0.0, h - 1.0);
            const int x0 = int(fx), y0 = int(fy), x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
            const double ax = fx - x0, ay = fy - y0;
            const QRgb* r0 = reinterpret_cast<const QRgb*>(s.constScanLine(y0));
            const QRgb* r1 = reinterpret_cast<const QRgb*>(s.constScanLine(y1));
            auto ch = [&](int sh) {
                const double top = ((r0[x0] >> sh) & 255) * (1 - ax) + ((r0[x1] >> sh) & 255) * ax;
                const double bot = ((r1[x0] >> sh) & 255) * (1 - ax) + ((r1[x1] >> sh) & 255) * ax;
                return clamp8(top * (1 - ay) + bot * ay);
            };
            dst[x] = qRgb(ch(16), ch(8), ch(0));
        }
    }
    return out;
}

// Transforms one annotation with the pixels and clips it to R. Returns false when too little remains visible.
static bool xform(const Annotation& a, const QTransform& T, const QRectF& R, Annotation& out, double minVisible = 0.25) {
    out = a;
    if (a.type == ShapeType::Box) {
        const QRectF b = a.bounds();
        const QPolygonF m = T.map(QPolygonF(QRectF(b)));
        const QRectF mb = m.boundingRect();
        const QRectF clip = mb.intersected(R);
        if (mb.width() < 1e-6 || mb.height() < 1e-6) return false;
        if (clip.width() < 2 || clip.height() < 2) return false;
        if ((clip.width() * clip.height()) / (mb.width() * mb.height()) < minVisible) return false;
        out.pts = {clip.topLeft(), clip.bottomRight()};
        return true;
    }
    for (QPointF& p : out.pts) p = T.map(p);
    if (T.determinant() < 0) {  // a mirror flips corner order; restore TL, TR, BR, BL semantics
        if (out.type == ShapeType::OrientedBox) { std::swap(out.pts[0], out.pts[1]); std::swap(out.pts[2], out.pts[3]); }
        if (out.type == ShapeType::Cuboid) {
            for (int o : {0, 4}) { std::swap(out.pts[o], out.pts[o + 1]); std::swap(out.pts[o + 2], out.pts[o + 3]); }
        }
    }
    const double full = out.area();
    if (full < 1e-6) return false;
    QPolygonF clipped = QPolygonF(out.outline()).intersected(QPolygonF(R));
    if (clipped.size() > 1 && clipped.first() == clipped.last()) clipped.removeLast();
    if (clipped.size() < 3) return false;
    Annotation probe = Annotation::polygon(0, clipped);
    if (probe.area() / full < minVisible) return false;
    if (out.type == ShapeType::Polygon) out.pts = clipped;
    return true;
}

static void mapPixels(QImage& img, const std::function<void(int&, int&, int&)>& fn) {
    img = img.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < img.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = qRed(row[x]), g = qGreen(row[x]), b = qBlue(row[x]);
            fn(r, g, b);
            row[x] = qRgb(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
        }
    }
}

static QImage gaussian(const QImage& src, double sigma) {
    const int rad = std::max(1, int(std::ceil(3 * sigma)));
    QVector<double> k(2 * rad + 1);
    double sum = 0;
    for (int i = -rad; i <= rad; ++i) sum += k[i + rad] = std::exp(-(i * i) / (2 * sigma * sigma));
    for (double& v : k) v /= sum;
    const QImage s = src.convertToFormat(QImage::Format_RGB32);
    const int w = s.width(), h = s.height();
    QImage tmp(w, h, QImage::Format_RGB32), out(w, h, QImage::Format_RGB32);
    for (int pass = 0; pass < 2; ++pass) {
        const QImage& in = pass == 0 ? s : tmp;
        QImage& dst = pass == 0 ? tmp : out;
        for (int y = 0; y < h; ++y) {
            QRgb* d = reinterpret_cast<QRgb*>(dst.scanLine(y));
            for (int x = 0; x < w; ++x) {
                double r = 0, g = 0, b = 0;
                for (int i = -rad; i <= rad; ++i) {
                    const int xx = pass == 0 ? std::clamp(x + i, 0, w - 1) : x;
                    const int yy = pass == 0 ? y : std::clamp(y + i, 0, h - 1);
                    const QRgb p = reinterpret_cast<const QRgb*>(in.constScanLine(yy))[xx];
                    const double kv = k[i + rad];
                    r += qRed(p) * kv; g += qGreen(p) * kv; b += qBlue(p) * kv;
                }
                d[x] = qRgb(clamp8(r), clamp8(g), clamp8(b));
            }
        }
    }
    return out;
}

static QTransform around(const QTransform& op, double cx, double cy) {
    return QTransform::fromTranslate(-cx, -cy) * op * QTransform::fromTranslate(cx, cy);
}

static void applyGeometry(Sample& s, const QTransform& T, QSize outSize) {
    QVector<Annotation> kept;
    for (const Annotation& a : s.items) {
        Annotation o;
        if (xform(a, T, QRectF(QPointF(0, 0), QSizeF(outSize)), o)) kept << o;
    }
    s.image = warp(s.image, T, outSize, QRect(QPoint(0, 0), outSize));
    s.items = kept;
}

// ---------------------------------------------------------------- single step

static bool applyStep(const AugStep& st, Sample& s, Rng& rng, const SampleProvider& other) {
    const int w = s.image.width(), h = s.image.height();
    const double cx = w / 2.0, cy = h / 2.0;
    auto prm = [&](const char* k) { return st.params.value(k); };
    const QString& id = st.id;

    // ---- geometry
    if (id == "hflip") { applyGeometry(s, QTransform(-1, 0, 0, 1, w, 0), s.image.size()); return true; }
    if (id == "vflip") { applyGeometry(s, QTransform(1, 0, 0, -1, 0, h), s.image.size()); return true; }
    if (id == "rot90") {
        const int k = uniInt(rng, 1, 3);
        const QSize outSize = (k % 2) ? QSize(h, w) : QSize(w, h);
        const QTransform T = QTransform::fromTranslate(-cx, -cy) * QTransform().rotate(90 * k) *
                             QTransform::fromTranslate(outSize.width() / 2.0, outSize.height() / 2.0);
        applyGeometry(s, T, outSize);
        return true;
    }
    if (id == "rotate") { applyGeometry(s, around(QTransform().rotate(uni(rng, -prm("max_deg"), prm("max_deg"))), cx, cy), s.image.size()); return true; }
    if (id == "scale") {
        const double f = uni(rng, prm("min"), std::max(prm("min"), prm("max")));
        applyGeometry(s, around(QTransform().scale(f, f), cx, cy), s.image.size());
        return true;
    }
    if (id == "translate") {
        applyGeometry(s, QTransform::fromTranslate(uni(rng, -prm("max_frac"), prm("max_frac")) * w, uni(rng, -prm("max_frac"), prm("max_frac")) * h), s.image.size());
        return true;
    }
    if (id == "shear") {
        const double sx = std::tan(uni(rng, -prm("max_deg"), prm("max_deg")) * M_PI / 180), sy = std::tan(uni(rng, -prm("max_deg"), prm("max_deg")) * M_PI / 180 * 0.5);
        applyGeometry(s, around(QTransform(1, sy, sx, 1, 0, 0), cx, cy), s.image.size());
        return true;
    }
    if (id == "perspective") {
        const double m = prm("max_frac");
        const QPolygonF from = QPolygonF() << QPointF(0, 0) << QPointF(w, 0) << QPointF(w, h) << QPointF(0, h);
        QPolygonF to;
        for (const QPointF& p : from) to << p + QPointF(uni(rng, -m, m) * w, uni(rng, -m, m) * h);
        QTransform T;
        if (!QTransform::quadToQuad(from, to, T)) return false;
        applyGeometry(s, T, s.image.size());
        return true;
    }
    if (id == "random_crop") {
        const double fw = uni(rng, prm("min_frac"), 1), fh = uni(rng, prm("min_frac"), 1);
        const double cw = fw * w, ch = fh * h, x0 = uni(rng, 0, w - cw), y0 = uni(rng, 0, h - ch);
        applyGeometry(s, QTransform::fromTranslate(-x0, -y0) * QTransform().scale(1 / fw, 1 / fh), s.image.size());
        return true;
    }

    // ---- color
    if (id == "brightness") { const double d = uni(rng, -prm("max"), prm("max")) * 255; mapPixels(s.image, [d](int& r, int& g, int& b) { r += d; g += d; b += d; }); return true; }
    if (id == "contrast") { const double f = 1 + uni(rng, -prm("max"), prm("max")); mapPixels(s.image, [f](int& r, int& g, int& b) { r = (r - 128) * f + 128; g = (g - 128) * f + 128; b = (b - 128) * f + 128; }); return true; }
    if (id == "saturation") {
        const double f = 1 + uni(rng, -prm("max"), prm("max"));
        mapPixels(s.image, [f](int& r, int& g, int& b) { const double y = 0.299 * r + 0.587 * g + 0.114 * b; r = y + (r - y) * f; g = y + (g - y) * f; b = y + (b - y) * f; });
        return true;
    }
    if (id == "hue") {
        const double th = uni(rng, -prm("max_deg"), prm("max_deg")) * M_PI / 180, c = std::cos(th), sn = std::sin(th);
        mapPixels(s.image, [c, sn](int& r, int& g, int& b) {
            const double Y = 0.299 * r + 0.587 * g + 0.114 * b, I = 0.596 * r - 0.274 * g - 0.322 * b, Q = 0.211 * r - 0.523 * g + 0.312 * b;
            const double I2 = I * c - Q * sn, Q2 = I * sn + Q * c;
            r = Y + 0.956 * I2 + 0.621 * Q2; g = Y - 0.272 * I2 - 0.647 * Q2; b = Y - 1.106 * I2 + 1.703 * Q2;
        });
        return true;
    }
    if (id == "gamma") {
        const double g = std::exp(uni(rng, -prm("max"), prm("max")));
        int lut[256];
        for (int i = 0; i < 256; ++i) lut[i] = clamp8(255 * std::pow(i / 255.0, g));
        mapPixels(s.image, [&lut](int& r, int& gg, int& b) { r = lut[r]; gg = lut[gg]; b = lut[b]; });
        return true;
    }
    if (id == "grayscale") { mapPixels(s.image, [](int& r, int& g, int& b) { r = g = b = int(0.299 * r + 0.587 * g + 0.114 * b); }); return true; }
    if (id == "invert") { mapPixels(s.image, [](int& r, int& g, int& b) { r = 255 - r; g = 255 - g; b = 255 - b; }); return true; }
    if (id == "solarize") { const int t = int(prm("threshold")); mapPixels(s.image, [t](int& r, int& g, int& b) { if (r >= t) r = 255 - r; if (g >= t) g = 255 - g; if (b >= t) b = 255 - b; }); return true; }
    if (id == "posterize") { const int mask = 0xFF << (8 - std::clamp(int(prm("bits")), 1, 7)); mapPixels(s.image, [mask](int& r, int& g, int& b) { r &= mask; g &= mask; b &= mask; }); return true; }
    if (id == "channel_shuffle") {
        int perm[3] = {0, 1, 2};
        std::shuffle(perm, perm + 3, rng);
        mapPixels(s.image, [&perm](int& r, int& g, int& b) { const int v[3] = {r, g, b}; r = v[perm[0]]; g = v[perm[1]]; b = v[perm[2]]; });
        return true;
    }
    if (id == "equalize") {
        const QImage img = s.image.convertToFormat(QImage::Format_RGB32);
        double hist[256] = {0}, cdf[256];
        for (int y = 0; y < img.height(); ++y) {
            const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
            for (int x = 0; x < img.width(); ++x) hist[qGray(row[x])]++;
        }
        double acc = 0;
        const double total = double(img.width()) * img.height();
        for (int i = 0; i < 256; ++i) { acc += hist[i]; cdf[i] = acc / total; }
        mapPixels(s.image, [&cdf](int& r, int& g, int& b) {
            const int y = qGray(qRgb(r, g, b));
            const double ny = cdf[y] * 255, f = y > 0 ? ny / y : 1.0;
            r *= f; g *= f; b *= f;
            if (y == 0) r = g = b = int(ny);
        });
        return true;
    }

    // ---- weather and light
    if (id == "fog") { const double a = uni(rng, 0.05, std::max(0.05, prm("max"))); mapPixels(s.image, [a](int& r, int& g, int& b) { r = r * (1 - a) + 225 * a; g = g * (1 - a) + 225 * a; b = b * (1 - a) + 225 * a; }); return true; }
    if (id == "vignette") {
        const double k = uni(rng, 0.1, std::max(0.1, prm("max"))), rmax = std::hypot(cx, cy);
        QImage& im = s.image;
        im = im.convertToFormat(QImage::Format_RGB32);
        for (int y = 0; y < im.height(); ++y) {
            QRgb* row = reinterpret_cast<QRgb*>(im.scanLine(y));
            for (int x = 0; x < im.width(); ++x) {
                const double d = std::hypot(x - cx, y - cy) / rmax, f = 1 - k * d * d;
                row[x] = qRgb(clamp8(qRed(row[x]) * f), clamp8(qGreen(row[x]) * f), clamp8(qBlue(row[x]) * f));
            }
        }
        return true;
    }
    if (id == "random_shadow") {
        const double dark = 1 - uni(rng, 0.1, std::max(0.1, prm("max")));
        const double ang = uni(rng, 0, M_PI), nx = std::cos(ang), ny = std::sin(ang);
        const double off = uni(rng, -0.3, 0.3) * std::hypot(w, h);
        QImage& im = s.image;
        im = im.convertToFormat(QImage::Format_RGB32);
        for (int y = 0; y < im.height(); ++y) {
            QRgb* row = reinterpret_cast<QRgb*>(im.scanLine(y));
            for (int x = 0; x < im.width(); ++x)
                if ((x - cx) * nx + (y - cy) * ny > off) row[x] = qRgb(clamp8(qRed(row[x]) * dark), clamp8(qGreen(row[x]) * dark), clamp8(qBlue(row[x]) * dark));
        }
        return true;
    }

    // ---- noise and blur
    if (id == "gaussian_noise") {
        const double sg = uni(rng, 1, std::max(1.0, prm("max_sigma")));
        mapPixels(s.image, [&](int& r, int& g, int& b) { r += norm(rng, sg); g += norm(rng, sg); b += norm(rng, sg); });
        return true;
    }
    if (id == "salt_pepper") {
        const double amt = uni(rng, 0, prm("amount"));
        mapPixels(s.image, [&](int& r, int& g, int& b) { const double u = uni(rng, 0, 1); if (u < amt / 2) r = g = b = 0; else if (u < amt) r = g = b = 255; });
        return true;
    }
    if (id == "gaussian_blur") { s.image = gaussian(s.image, uni(rng, 0.3, std::max(0.3, prm("max_sigma")))); return true; }
    if (id == "motion_blur") {
        const int len = uniInt(rng, 3, std::max(3, int(prm("max_len"))));
        const double ang = uni(rng, 0, M_PI), dx = std::cos(ang), dy = std::sin(ang);
        const QImage src = s.image.convertToFormat(QImage::Format_RGB32);
        QImage out(src.size(), QImage::Format_RGB32);
        for (int y = 0; y < src.height(); ++y) {
            QRgb* d = reinterpret_cast<QRgb*>(out.scanLine(y));
            for (int x = 0; x < src.width(); ++x) {
                double r = 0, g = 0, b = 0;
                for (int i = 0; i < len; ++i) {
                    const double t = i - (len - 1) / 2.0;
                    const int xx = std::clamp(int(std::lround(x + dx * t)), 0, src.width() - 1), yy = std::clamp(int(std::lround(y + dy * t)), 0, src.height() - 1);
                    const QRgb p = reinterpret_cast<const QRgb*>(src.constScanLine(yy))[xx];
                    r += qRed(p); g += qGreen(p); b += qBlue(p);
                }
                d[x] = qRgb(clamp8(r / len), clamp8(g / len), clamp8(b / len));
            }
        }
        s.image = out;
        return true;
    }
    if (id == "sharpen") {
        const double amt = uni(rng, 0.2, std::max(0.2, prm("max_amount")));
        const QImage blur = gaussian(s.image, 1.5), src = s.image.convertToFormat(QImage::Format_RGB32);
        QImage out(src.size(), QImage::Format_RGB32);
        for (int y = 0; y < src.height(); ++y) {
            const QRgb* a = reinterpret_cast<const QRgb*>(src.constScanLine(y));
            const QRgb* b = reinterpret_cast<const QRgb*>(blur.constScanLine(y));
            QRgb* d = reinterpret_cast<QRgb*>(out.scanLine(y));
            for (int x = 0; x < src.width(); ++x)
                d[x] = qRgb(clamp8(qRed(a[x]) + amt * (qRed(a[x]) - qRed(b[x]))), clamp8(qGreen(a[x]) + amt * (qGreen(a[x]) - qGreen(b[x]))), clamp8(qBlue(a[x]) + amt * (qBlue(a[x]) - qBlue(b[x]))));
        }
        s.image = out;
        return true;
    }
    if (id == "jpeg") {
        QByteArray ba;
        QBuffer buf(&ba);
        buf.open(QIODevice::WriteOnly);
        const int q = uniInt(rng, std::clamp(int(prm("min_quality")), 1, 95), 95);
        if (!s.image.save(&buf, "JPG", q)) return false;
        QImage back;
        if (!back.loadFromData(ba, "JPG")) return false;
        s.image = back.convertToFormat(QImage::Format_RGB32);
        return true;
    }

    // ---- occlusion
    if (id == "cutout") {
        s.image = s.image.convertToFormat(QImage::Format_RGB32);
        const int n = uniInt(rng, 1, std::max(1, int(prm("holes"))));
        for (int i = 0; i < n; ++i) {
            const int rw = int(uni(rng, 0.02, prm("max_size")) * w) + 1, rh = int(uni(rng, 0.02, prm("max_size")) * h) + 1;
            const int x0 = uniInt(rng, 0, std::max(0, w - rw)), y0 = uniInt(rng, 0, std::max(0, h - rh));
            const bool noise = uniInt(rng, 0, 1);
            const int gray = uniInt(rng, 0, 255);
            for (int y = y0; y < std::min(h, y0 + rh); ++y) {
                QRgb* row = reinterpret_cast<QRgb*>(s.image.scanLine(y));
                for (int x = x0; x < std::min(w, x0 + rw); ++x) row[x] = noise ? qRgb(uniInt(rng, 0, 255), uniInt(rng, 0, 255), uniInt(rng, 0, 255)) : qRgb(gray, gray, gray);
            }
        }
        return true;
    }

    // ---- multi-image
    if (id == "mixup") {
        Sample o;
        if (!other || !other(o)) return false;
        const QTransform T = QTransform().scale(double(w) / o.image.width(), double(h) / o.image.height());
        const QImage b = warp(o.image, T, s.image.size(), QRect(QPoint(0, 0), s.image.size()));
        const double lam = uni(rng, 0.4, 0.6);
        s.image = s.image.convertToFormat(QImage::Format_RGB32);
        for (int y = 0; y < h; ++y) {
            QRgb* a = reinterpret_cast<QRgb*>(s.image.scanLine(y));
            const QRgb* c = reinterpret_cast<const QRgb*>(b.constScanLine(y));
            for (int x = 0; x < w; ++x) a[x] = qRgb(clamp8(qRed(a[x]) * lam + qRed(c[x]) * (1 - lam)), clamp8(qGreen(a[x]) * lam + qGreen(c[x]) * (1 - lam)), clamp8(qBlue(a[x]) * lam + qBlue(c[x]) * (1 - lam)));
        }
        for (const Annotation& a : o.items) { Annotation t; if (xform(a, T, QRectF(0, 0, w, h), t)) s.items << t; }
        return true;
    }
    if (id == "mosaic") {
        Sample parts[4];
        parts[0] = s;
        for (int i = 1; i < 4; ++i) if (!other || !other(parts[i])) return false;
        const double mx = uni(rng, 0.3, 0.7) * w, my = uni(rng, 0.3, 0.7) * h;
        const QRectF quads[4] = {QRectF(0, 0, mx, my), QRectF(mx, 0, w - mx, my), QRectF(0, my, mx, h - my), QRectF(mx, my, w - mx, h - my)};
        QImage canvas(w, h, QImage::Format_RGB32);
        canvas.fill(kFill);
        QVector<Annotation> items;
        for (int i = 0; i < 4; ++i) {
            const QRectF& Q = quads[i];
            const int iw = parts[i].image.width(), ih = parts[i].image.height();
            const double sc = std::max(Q.width() / iw, Q.height() / ih);
            const double ox = uni(rng, 0, std::max(0.0, iw * sc - Q.width())), oy = uni(rng, 0, std::max(0.0, ih * sc - Q.height()));
            const QTransform T = QTransform().scale(sc, sc) * QTransform::fromTranslate(Q.x() - ox, Q.y() - oy);
            canvas = warp(parts[i].image, T, QSize(w, h), Q.toAlignedRect().intersected(QRect(0, 0, w, h)), canvas);
            for (const Annotation& a : parts[i].items) { Annotation t; if (xform(a, T, Q, t, 0.3)) items << t; }
        }
        s.image = canvas;
        s.items = items;
        return true;
    }
    return false;
}

Sample augment(const Sample& in, const QVector<AugStep>& pipeline, std::mt19937& rng, const SampleProvider& other) {
    Sample s = in;
    s.image = s.image.convertToFormat(QImage::Format_RGB32);
    for (const AugStep& st : pipeline) {
        if (!st.enabled || uni(rng, 0, 1) >= st.prob) continue;
        applyStep(st, s, rng, other);
    }
    return s;
}

// ---------------------------------------------------------------- dataset job

bool runAugmentJob(Project& p, const AugJobOptions& o, QString* err, const std::function<bool(int, int)>& progress) {
    const FormatInfo* fi = formatInfo(o.format);
    if (!fi || !fi->perImage) { if (err) *err = "Choose a per-image format"; return false; }
    QStringList labeled;
    for (const QString& img : p.images) if (p.hasLabels(img)) labeled << img;
    if (labeled.isEmpty()) { if (err) *err = "No labeled images to augment"; return false; }

    std::mt19937 rng(o.seed);
    QDir().mkpath(o.outDir + "/images");
    QDir().mkpath(o.outDir + "/labels");

    auto load = [&](const QString& path, Sample& out, ImageDoc* docOut = nullptr) {
        ImageDoc d;
        if (!p.loadDoc(path, d)) return false;
        QImageReader r(path);
        r.setAutoTransform(true);
        out.image = r.read();
        out.items = d.items;
        if (docOut) *docOut = d;
        return !out.image.isNull();
    };
    SampleProvider other = [&](Sample& s) {
        for (int tries = 0; tries < 5; ++tries)
            if (load(labeled[uniInt(rng, 0, labeled.size() - 1)], s)) return true;
        return false;
    };
    auto save = [&](const QString& base, const QImage& img, const QVector<Annotation>& items, const QString& src) {
        ImageDoc d;
        d.path = o.outDir + "/images/" + base + "." + QFileInfo(src).suffix();
        d.size = img.size();
        d.items = items;
        if (!img.save(d.path, nullptr, 95)) return false;
        return writeLabels(o.format, o.outDir + "/labels/" + base + "." + fi->ext, d, p.labels, nullptr);
    };

    const int total = labeled.size() * (o.copies + (o.keepOriginals ? 1 : 0));
    int done = 0;
    for (const QString& path : labeled) {
        Sample s;
        if (!load(path, s)) continue;
        const QString stem = QFileInfo(path).completeBaseName();
        if (o.keepOriginals) {
            if (!save(stem, s.image, s.items, path)) { if (err) *err = "Cannot write " + stem; return false; }
            if (progress && !progress(++done, total)) { if (err) *err = "Cancelled"; return false; }
        }
        for (int k = 0; k < o.copies; ++k) {
            Sample a;
            for (int tries = 0; tries < 4; ++tries) {  // retry when geometry pushed every object out of frame
                a = augment(s, o.pipeline, rng, other);
                if (!a.items.isEmpty() || s.items.isEmpty()) break;
            }
            if (!save(QString("%1_aug%2").arg(stem).arg(k + 1), a.image, a.items, path)) { if (err) *err = "Cannot write augmented " + stem; return false; }
            if (progress && !progress(++done, total)) { if (err) *err = "Cancelled"; return false; }
        }
    }
    QFile cls(o.outDir + "/classes.txt");
    if (cls.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) cls.write((p.labels.names.join('\n') + '\n').toUtf8());
    if (o.format.startsWith("yolo")) {
        QFile y(o.outDir + "/data.yaml");
        if (y.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            QString s = "path: " + QDir(o.outDir).absolutePath() + "\ntrain: images\nval: images\n";
            if (o.format == "yolo-cuboid") s += "kpt_shape: [8, 3]\n";
            s += "names:\n";
            for (int i = 0; i < p.labels.names.size(); ++i) s += QString("  %1: %2\n").arg(i).arg(p.labels.names[i]);
            y.write(s.toUtf8());
        }
    }
    return true;
}

}  // namespace lablee
