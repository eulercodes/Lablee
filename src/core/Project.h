#pragma once
#include <QMap>
#include <QStringList>
#include <functional>

#include "Annotation.h"

namespace lablee {

class Project {
public:
    Task task = Task::Detect;
    LabelSet labels;
    QString imageDir;
    QString outDir;
    QStringList formats;  // enabled per-image formats for the current task
    bool sidecar = true;  // also write <out>/.lablee/<image>.json for lossless reload
    QStringList images;   // absolute paths, natural sorted

    bool openDir(const QString& dir);
    void setOutDir(const QString& dir);
    void setTask(Task t);
    void saveMeta() const;

    QString labelPath(const QString& fmt, const QString& image) const;
    QString sidecarPath(const QString& image) const;
    bool hasLabels(const QString& image) const;
    bool loadDoc(const QString& image, ImageDoc& doc);
    bool saveDoc(const ImageDoc& doc, QString* err = nullptr);

    struct ExportOptions {
        QString format = "yolo";
        QString outDir;
        double train = 0.8, val = 0.1, test = 0.1;
        int seed = 0;
        bool copyImages = true;
        bool includeUnlabeled = false;
    };
    // progress(done, total) returns false to cancel.
    bool exportDataset(const ExportOptions& o, QString* err, const std::function<bool(int, int)>& progress);

    struct Usage { int images = 0, annotations = 0; };
    Usage classUsage(int classId);
    // Deletes class `from` (to < 0: its annotations are removed) or merges it into `to`, then renumbers
    // every higher class id in every label file so existing datasets stay consistent.
    bool removeClass(int from, int to, QString* err = nullptr);
    // Imports a COCO file, matching images by file name. Returns matched image count (-1 on error).
    int importCoco(const QString& file, bool replaceExisting, QString* err = nullptr);

    static QStringList imageFilters();

private:
    QString metaPath() const;
    void loadMeta();
    QMap<QString, QStringList> formatsByTask_;
};

}  // namespace lablee
