#pragma once
#include <QCache>
#include <QImage>
#include <QMutex>
#include <QString>

namespace lablee {

// Thread-safe LRU cache of decoded images with a byte budget. Entries are keyed by path, modification time and size,
// so a file replaced on disk is never served stale.
class ImageCache {
public:
    explicit ImageCache(qint64 budgetBytes = 512LL * 1024 * 1024);
    void setBudget(qint64 bytes);
    qint64 budget() const;
    QImage get(const QString& path);
    bool contains(const QString& path);
    void put(const QString& path, const QImage& image);
    void clear();
    qint64 bytes() const;
    int count() const;

private:
    static QString keyFor(const QString& path);
    mutable QMutex mutex_;
    QCache<QString, QImage> cache_;  // cost in KiB so budgets above 2 GiB fit the int cost
    qint64 budget_;
};

}  // namespace lablee
