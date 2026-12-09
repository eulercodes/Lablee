#pragma once
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QThreadPool>
#include <QVector>

#include "ImageCache.h"

namespace lablee {

// Decodes images on worker threads, fills the cache, and reports back on the owner's thread.
// Requests for a path already in flight are merged; prefetch() warms the cache without a callback.
class ImageLoader : public QObject {
    Q_OBJECT
public:
    explicit ImageLoader(ImageCache* cache, QObject* parent = nullptr);
    ~ImageLoader() override;
    void request(const QString& path, int token);
    void prefetch(const QString& path);
    int pending() const { return inflight_.size(); }

signals:
    void loaded(const QString& path, int token, const QImage& image, const QString& error);

private:
    void start(const QString& path);
    void finished(const QString& path, const QImage& image, const QString& error);

    ImageCache* cache_;
    QThreadPool pool_;
    QSet<QString> inflight_;
    QHash<QString, QVector<int>> waiters_;
};

}  // namespace lablee
