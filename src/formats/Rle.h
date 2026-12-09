#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QPolygonF>
#include <QVector>

namespace lablee {

// Decodes a COCO RLE object {"size": [h, w], "counts": <compressed string | list of run lengths>} into a
// row-major mask with one byte per pixel (0 or 1). Runs follow the COCO convention: column-major, starting with
// background. Returns false on malformed input.
bool decodeCocoRle(const QJsonObject& seg, int* width, int* height, QByteArray* mask, QString* err = nullptr);

// Outer contour of every 8-connected foreground component, traced along pixel edges and simplified with
// Ramer-Douglas-Peucker (epsilon in pixels). Holes are not represented. Components smaller than minPixels are dropped.
QVector<QPolygonF> maskToPolygons(const QByteArray& mask, int width, int height, double epsilon = 1.0, int minPixels = 4);

}  // namespace lablee
