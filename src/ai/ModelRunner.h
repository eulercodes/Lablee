#pragma once
#include <QJsonObject>
#include <QList>
#include <QString>
#include <functional>

#include "core/Annotation.h"

namespace lablee {

// A "teacher" model used to pre-label images (knowledge distillation / pseudo-labeling).
// Local profiles run a command inside an optional Python virtual environment.
// Remote profiles call an HTTP endpoint with arbitrary headers (API keys, bearer tokens, query keys).
// Secrets should be written as ${ENV_NAME}; they are read from the environment at run time and never stored.
struct ModelProfile {
    enum Kind { Local, Remote };
    QString name = "New model";
    Kind kind = Local;

    // local
    QString venvDir;        // optional; its python and bin/Scripts dir are put first on PATH
    QString workDir;        // optional working directory
    QString setupCommands;  // one command per line, run on demand ("Run setup"): create venv, pip install, download weights
    QString command;        // e.g. {python} teacher.py --image {image} --out {output} --conf {conf}
    QString envVars;        // KEY=VALUE per line

    // remote
    QString url;
    QString method = "POST";
    QString bodyMode = "multipart";  // multipart | raw | base64json
    QString fileField = "file";
    QString headers;        // "Name: value" per line
    QString extraFields;    // KEY=VALUE per line (form fields or JSON keys)

    // shared
    QString outputFormat = "lablee";  // local file format: lablee | yolo | yolo-seg | yolo-obb | voc | dota. Remote is always JSON.
    double confidence = 0.25;
    int timeoutSec = 120;

    QJsonObject toJson() const;
    static ModelProfile fromJson(const QJsonObject& o);
    static QList<ModelProfile> loadAll();
    static void saveAll(const QList<ModelProfile>& list);
};

struct ModelResult {
    bool ok = false;
    QString error;
    QString log;  // stderr tail / HTTP status
    QVector<Annotation> items;
};

using CancelFn = std::function<bool()>;
using LogFn = std::function<void(const QString&)>;

namespace ModelRunner {

// Replaces ${NAME} with environment values. Unknown names are reported through `missing`.
QString expandEnv(const QString& text, QStringList* missing = nullptr);
QString venvPython(const QString& venvDir);
QString systemPython();
bool runSetup(const ModelProfile& p, const LogFn& log, QString* err, const CancelFn& cancelled = {});
ModelResult predict(const ModelProfile& p, const QString& imagePath, LabelSet& labels, bool addNewClasses,
                    const CancelFn& cancelled = {});
// Accepts Lablee JSON and common detector JSON shapes (predictions / detections / boxes, xyxy / xywh / polygons / obb).
QVector<Annotation> parseDetections(const QByteArray& json, LabelSet& labels, bool addNewClasses, double minScore, QString* err = nullptr);

}  // namespace ModelRunner
}  // namespace lablee
