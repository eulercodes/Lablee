#pragma once
#include <QMap>
#include <QStringList>
#include <functional>

#include "Annotation.h"

namespace lablee {

// How a document was loaded, so the UI can react to conflicts without every caller caring.
struct LoadInfo {
    QString source = "none";         // "sidecar", a format id, or "none"
    QStringList externallyModified;  // formats whose file no longer matches what Lablee last wrote
    QStringList warnings;
    bool sidecarCorrupt = false;
    bool imageChanged = false;       // image size or byte length differs from the labeled image
};
enum class SaveStatus { Ok, Conflict, Error };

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
    // Canonical source: the .lablee sidecar when enabled (it carries a revision and the hash of every export Lablee
    // wrote). Export files are read only when there is no valid sidecar, or when `preferFormat` names a format whose
    // file was modified outside Lablee. Timestamps are never used.
    bool loadDoc(const QString& image, ImageDoc& doc, LoadInfo* info = nullptr, const QString& preferFormat = QString());
    bool loadDocWith(LabelSet& labels, const QString& image, ImageDoc& doc, LoadInfo* info = nullptr, const QString& preferFormat = QString()) const;
    // Writes the sidecar first (it is the commit record), then each export, all atomically. Without `force` the save
    // is refused with Conflict when another writer saved a newer revision since this document was loaded.
    SaveStatus saveDocChecked(ImageDoc& doc, QString* err = nullptr, bool force = false);
    bool saveDoc(ImageDoc& doc, QString* err = nullptr) { return saveDocChecked(doc, err, true) == SaveStatus::Ok; }
    int diskRevision(const QString& image) const;  // -1 when there is no readable sidecar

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
    bool removeClass(int from, int to, QString* err = nullptr, const std::function<bool(int, int)>& progress = {});
    // Imports a COCO file, matching images by file name. Returns matched image count (-1 on error).
    int importCoco(const QString& file, bool replaceExisting, QString* err = nullptr, const std::function<bool(int, int)>& progress = {});

    static QStringList imageFilters();

private:
    QString metaPath() const;
    void loadMeta();
    QMap<QString, QStringList> formatsByTask_;
};

}  // namespace lablee
