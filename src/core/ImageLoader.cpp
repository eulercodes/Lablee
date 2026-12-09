#include "ImageLoader.h"

#include <QImageReader>
#include <QPointer>
#include <QRunnable>

namespace lablee {

ImageLoader::ImageLoader(ImageCache* cache, QObject* parent) : QObject(parent), cache_(cache) {
    pool_.setMaxThreadCount(std::max(2, std::min(4, QThread::idealThreadCount() / 2)));
}

ImageLoader::~ImageLoader() { pool_.waitForDone(); }

void ImageLoader::start(const QString& path) {
    if (inflight_.contains(path)) return;
    inflight_.insert(path);
    QPointer<ImageLoader> self(this);
    ImageCache* cache = cache_;
    pool_.start(QRunnable::create([self, cache, path] {
        QImageReader r(path);
        r.setAutoTransform(true);
        QImage img = r.read();
        const QString err = img.isNull() ? r.errorString() : QString();
        if (!img.isNull()) cache->put(path, img);
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, path, img, err] { if (self) self->finished(path, img, err); }, Qt::QueuedConnection);
    }));
}

void ImageLoader::finished(const QString& path, const QImage& image, const QString& error) {
    inflight_.remove(path);
    const QVector<int> tokens = waiters_.take(path);
    for (int t : tokens) emit loaded(path, t, image, error);
}

void ImageLoader::request(const QString& path, int token) {
    const QImage cached = cache_->get(path);
    if (!cached.isNull()) {
        QMetaObject::invokeMethod(this, [this, path, token, cached] { emit loaded(path, token, cached, QString()); }, Qt::QueuedConnection);
        return;
    }
    waiters_[path].push_back(token);
    start(path);
}

void ImageLoader::prefetch(const QString& path) {
    if (cache_->contains(path)) return;
    start(path);
}

}  // namespace lablee
