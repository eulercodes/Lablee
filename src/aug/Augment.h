#pragma once
#include <QByteArray>
#include <QImage>
#include <QMap>
#include <QVector>
#include <functional>
#include <random>

#include "core/Annotation.h"

namespace lablee {

class Project;

struct AugParam {
    QString key, label;
    double min, max, def;
    int decimals;
};
struct AugSpec {
    QString id, name, group, help;
    QList<AugParam> params;
};

const QList<AugSpec>& augCatalog();
const AugSpec* augSpec(const QString& id);

struct AugStep {
    QString id;
    bool enabled = false;
    double prob = 0.5;
    QMap<QString, double> params;
};

QVector<AugStep> defaultPipeline();                    // every transform, disabled, default parameters
QVector<AugStep> presetPipeline(const QString& name);  // "light", "medium", "heavy"
QByteArray pipelineToJson(const QVector<AugStep>& p);
QVector<AugStep> pipelineFromJson(const QByteArray& json);

struct Sample {
    QImage image;
    QVector<Annotation> items;
};
// Supplies a random second sample for multi-image transforms (mosaic, mixup). Return false if none.
using SampleProvider = std::function<bool(Sample&)>;

// Applies the enabled steps in catalog order. Geometric steps move and clip annotations with the pixels.
Sample augment(const Sample& in, const QVector<AugStep>& pipeline, std::mt19937& rng, const SampleProvider& other = {});

struct AugJobOptions {
    QString format = "yolo";
    QString outDir;
    int copies = 3;
    int seed = 0;
    bool keepOriginals = true;
    QVector<AugStep> pipeline;
};
// Writes an augmented dataset (images/ + labels/ + classes.txt + data.yaml) from all labeled images of the project.
bool runAugmentJob(Project& project, const AugJobOptions& o, QString* err, const std::function<bool(int, int)>& progress);

}  // namespace lablee
