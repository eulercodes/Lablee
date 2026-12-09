#include "ImageCache.h"

#include <QFileInfo>
#include <QMutexLocker>

namespace lablee {

ImageCache::ImageCache(qint64 budgetBytes) : budget_(budgetBytes) { cache_.setMaxCost(int(std::min<qint64>(budgetBytes / 1024, INT_MAX))); }

QString ImageCache::keyFor(const QString& path) {
    const QFileInfo fi(path);
    return path + "|" + QString::number(fi.lastModified().toMSecsSinceEpoch()) + "|" + QString::number(fi.size());
}

void ImageCache::setBudget(qint64 bytes) {
    QMutexLocker l(&mutex_);
    budget_ = bytes;
    cache_.setMaxCost(int(std::min<qint64>(bytes / 1024, INT_MAX)));
}

qint64 ImageCache::budget() const {
    QMutexLocker l(&mutex_);
    return budget_;
}

QImage ImageCache::get(const QString& path) {
    const QString key = keyFor(path);
    QMutexLocker l(&mutex_);
    const QImage* im = cache_.object(key);
    return im ? *im : QImage();
}

bool ImageCache::contains(const QString& path) {
    const QString key = keyFor(path);
    QMutexLocker l(&mutex_);
    return cache_.contains(key);
}

void ImageCache::put(const QString& path, const QImage& image) {
    if (image.isNull()) return;
    const QString key = keyFor(path);
    QMutexLocker l(&mutex_);
    cache_.insert(key, new QImage(image), int(image.sizeInBytes() / 1024) + 1);  // dropped at once if larger than the budget
}

void ImageCache::clear() {
    QMutexLocker l(&mutex_);
    cache_.clear();
}

qint64 ImageCache::bytes() const {
    QMutexLocker l(&mutex_);
    return qint64(cache_.totalCost()) * 1024;
}

int ImageCache::count() const {
    QMutexLocker l(&mutex_);
    return cache_.size();
}

}  // namespace lablee
