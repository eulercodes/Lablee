#pragma once
#include <QList>
#include <QString>
#include <QStringList>

#include "core/Annotation.h"

namespace lablee {

struct FormatInfo {
    QString id;
    QString name;
    QString ext;       // without dot
    bool perImage;     // false: dataset-level file (COCO)
    QList<Task> tasks;
};

const QList<FormatInfo>& allFormats();
const FormatInfo* formatInfo(const QString& id);
QList<FormatInfo> formatsForTask(Task t);
QStringList defaultFormats(Task t);

// doc.size must be set before readLabels() (needed to de-normalize YOLO coordinates).
// Serializes one document to the bytes that writeLabels() would store (also used for content hashes).
bool encodeLabels(const QString& fmt, const ImageDoc& doc, const LabelSet& ls, QByteArray* out);
bool writeLabels(const QString& fmt, const QString& file, const ImageDoc& doc, const LabelSet& ls, QString* err = nullptr);
bool readLabels(const QString& fmt, const QString& file, ImageDoc& doc, LabelSet& ls, QString* err = nullptr);
// Reads a COCO file into one ImageDoc per image. doc.path holds the bare file_name from the JSON.
bool readCoco(const QString& file, QVector<ImageDoc>& out, LabelSet& ls, QString* err = nullptr);
bool writeCoco(const QString& file, const QVector<ImageDoc>& docs, const LabelSet& ls, QString* err = nullptr);

}  // namespace lablee
