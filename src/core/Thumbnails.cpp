#include "Thumbnails.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QPointer>
#include <QRunnable>
#include <QStandardPaths>

#include "FileUtil.h"

namespace lablee {

QImage makeThumbnail(const QString& path, int size) {
    QImageReader r(path);
    r.setAutoTransform(true);
    const QSize full = r.size();
    if (full.isValid() && (full.width() > size || full.height() > size)) r.setScaledSize(full.scaled(size, size, Qt::KeepAspectRatio));
    QImage img = r.read();
    if (img.isNull()) return {};
    if (img.width() > size || img.height() > size) img = img.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img;
}

ThumbnailService::ThumbnailService(int size, QObject* parent) : QObject(parent), size_(size) {
    cacheDir_ = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/thumbs";
    pool_.setMaxThreadCount(2);
}

ThumbnailService::~ThumbnailService() { pool_.waitForDone(); }

QString ThumbnailService::cacheFileFor(const QString& dir, const QString& path, int size) {
    const QFileInfo fi(path);
    const QByteArray key = (path + "|" + QString::number(fi.lastModified().toMSecsSinceEpoch()) + "|" + QString::number(fi.size()) + "|" + QString::number(size)).toUtf8();
    return dir + "/" + QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex()) + ".png";
}

void ThumbnailService::request(const QString& path) {
    if (inflight_.contains(path)) return;
    inflight_.insert(path);
    QPointer<ThumbnailService> self(this);
    const QString dir = cacheDir_;
    const int size = size_;
    pool_.start(QRunnable::create([self, dir, path, size] {
        const QString cacheFile = cacheFileFor(dir, path, size);
        QImage img(cacheFile);
        if (img.isNull()) {
            img = makeThumbnail(path, size);
            if (!img.isNull()) {
                QByteArray png;
                QBuffer b(&png);
                b.open(QIODevice::WriteOnly);
                img.save(&b, "PNG");
                writeFileAtomic(cacheFile, png);
            }
        }
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, path, img] {
            if (!self) return;
            self->inflight_.remove(path);
            emit self->ready(path, img);
        }, Qt::QueuedConnection);
    }));
}

}  // namespace lablee
