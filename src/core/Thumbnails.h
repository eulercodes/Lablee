#pragma once
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QThreadPool>

namespace lablee {

// Aspect-preserving thumbnail that fits in size x size. JPEG decoding uses scaled reads, which is much cheaper
// than decoding the full image.
QImage makeThumbnail(const QString& path, int size);

// Background thumbnail generation with a persistent on-disk cache (keyed by path, mtime, size and thumbnail size).
class ThumbnailService : public QObject {
    Q_OBJECT
public:
    explicit ThumbnailService(int size = 64, QObject* parent = nullptr);
    ~ThumbnailService() override;
    void setCacheDir(const QString& dir) { cacheDir_ = dir; }
    QString cacheDir() const { return cacheDir_; }
    int size() const { return size_; }
    void request(const QString& path);  // emits ready() later; repeated requests while pending are ignored
    static QString cacheFileFor(const QString& dir, const QString& path, int size);

signals:
    void ready(const QString& path, const QImage& thumb);

private:
    int size_;
    QString cacheDir_;
    QThreadPool pool_;
    QSet<QString> inflight_;
};

}  // namespace lablee
