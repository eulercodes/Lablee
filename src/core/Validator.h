#pragma once
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

#include "Annotation.h"
#include "Project.h"

namespace lablee {

enum class Severity { Info, Warning, Error };
QString severityName(Severity s);

struct Issue {
    Severity severity = Severity::Warning;
    QString code;     // stable id, see README: coord-out, degenerate, class-invalid, duplicate, class-conflict, ...
    QString image;    // image path (or file for dataset checks)
    QString file;     // label file the problem was found in, if any
    int index = -1;   // annotation index in the image (0 based), -1 when not about one annotation
    int line = 0;     // line number in the label file, 0 when unknown
    QString message;
    bool fixable = false;
};

struct ValidateOptions {
    bool coordinates = true, degenerate = true, classes = true, duplicates = true, pairs = true, files = true;
    bool reportUnlabeled = true;  // images without any label file (valid as background, reported as info)
    double tolerancePx = 0.5;     // how far outside the image a coordinate may be
    double minSizePx = 1.0;       // smaller boxes / polygons are degenerate
    double duplicateIou = 0.95;
};

struct ValidationReport {
    QVector<Issue> issues;
    int images = 0, labeledImages = 0, annotations = 0;
    QStringList summary;  // human readable lines (split statistics etc.)
    bool cancelled = false;
    int count(Severity s) const;
    QMap<QString, int> byCode() const;
    bool hasErrors() const { return count(Severity::Error) > 0; }
};

using ProgressFn = std::function<bool(int, int)>;  // return false to cancel

// Checks every image of the project: label files are linted raw (so malformed lines are seen, not skipped),
// then the canonical annotations are checked for geometry, classes and duplicates.
ValidationReport validateProject(Project& p, const ValidateOptions& o, const ProgressFn& progress = {});

// Checks an exported dataset folder (images/<split>/, labels/<split>/ or annotations/instances_<split>.json):
// pairs, class ids, and leakage or imbalance between train, val and test.
ValidationReport validateDataset(const QString& root, const QString& format, const ProgressFn& progress = {});

struct FixOptions {
    bool clamp = true, removeDegenerate = true, removeDuplicates = true;
    double tolerancePx = 0.5, minSizePx = 1.0, duplicateIou = 0.95;
};
struct FixResult {
    int images = 0, clamped = 0, removedDegenerate = 0, removedDuplicates = 0;
    QString error;
};
// Applies the automatic fixes to the given images (all labeled images when empty) and saves them.
FixResult fixProject(Project& p, const QStringList& images, const FixOptions& o, const ProgressFn& progress = {});

QString reportToText(const ValidationReport& r);
QByteArray reportToJson(const ValidationReport& r);
QByteArray reportToCsv(const ValidationReport& r);

}  // namespace lablee
