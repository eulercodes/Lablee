// Large dataset infrastructure: LRU cache, async loader, thumbnails, background jobs, and a few timings.
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImage>
#include <QImageReader>
#include <QThread>
#include <QPainter>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

#include "core/ImageCache.h"
#include "core/ImageLoader.h"
#include "core/JobRunner.h"
#include "core/Project.h"
#include "core/Thumbnails.h"

using namespace lablee;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static void waitFor(const std::function<bool()>& done, int timeoutMs = 15000) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < timeoutMs) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

static QImage noisy(int w, int h, int seed) {
    QImage img(w, h, QImage::Format_RGB32);
    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x) row[x] = qRgb((x * 3 + seed) & 255, (y * 5 + seed * 7) & 255, ((x ^ y) + seed) & 255);
    }
    return img;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;

    // 1. Cache: budget respected, least recently used goes first, replaced files miss.
    {
        ImageCache c(3LL * 1024 * 1024 + 200 * 1024);
        const QImage one = noisy(512, 512, 1);  // 1 MiB each
        for (int i = 0; i < 5; ++i) { one.save(QString("%1/c%2.png").arg(tmp.path()).arg(i)); }
        for (int i = 0; i < 3; ++i) c.put(QString("%1/c%2.png").arg(tmp.path()).arg(i), one);
        CHECK(c.count() == 3);
        CHECK(!c.get(tmp.path() + "/c0.png").isNull());  // touch c0: c1 is now the oldest
        c.put(tmp.path() + "/c3.png", one);
        CHECK(c.bytes() <= c.budget());
        CHECK(c.get(tmp.path() + "/c1.png").isNull());
        CHECK(!c.get(tmp.path() + "/c0.png").isNull() && !c.get(tmp.path() + "/c3.png").isNull());
        c.put(tmp.path() + "/huge.png", noisy(2000, 2000, 2));  // larger than the whole budget: not stored
        CHECK(!c.contains(tmp.path() + "/huge.png"));
        QImage replaced = noisy(100, 100, 9);
        replaced.save(tmp.path() + "/c0.png");  // same path, new content
        CHECK(c.get(tmp.path() + "/c0.png").isNull());
    }

    // 2. Loader: tokens delivered, duplicate requests merged, prefetch fills the cache without a callback.
    {
        ImageCache cache(256LL * 1024 * 1024);
        ImageLoader loader(&cache);
        QStringList paths;
        for (int i = 0; i < 6; ++i) {
            paths << QString("%1/l%2.jpg").arg(tmp.path()).arg(i);
            noisy(800, 600, i).save(paths.last(), "JPG", 90);
        }
        QVector<int> got;
        QVector<QString> errs;
        QObject::connect(&loader, &ImageLoader::loaded, [&](const QString&, int token, const QImage& img, const QString& e) {
            got << token;
            if (img.isNull()) errs << e;
        });
        loader.request(paths[0], 1);
        loader.request(paths[0], 2);  // same file in flight: merged
        loader.request(paths[1], 3);
        loader.prefetch(paths[2]);
        waitFor([&] { return got.size() >= 3 && cache.contains(paths[2]); });
        CHECK(got.size() == 3 && got.contains(1) && got.contains(2) && got.contains(3));
        CHECK(cache.count() == 3);
        loader.request(paths[0], 4);  // cache hit
        waitFor([&] { return got.contains(4); });
        CHECK(got.contains(4));
        loader.request(tmp.path() + "/missing.jpg", 5);
        waitFor([&] { return got.contains(5); });
        CHECK(got.contains(5) && errs.size() == 1);
    }

    // 3. Thumbnails: fit the box, keep aspect, persist on disk, reload from disk.
    {
        QImage big = noisy(4000, 3000, 3);
        const QString bigPath = tmp.path() + "/big.jpg";
        big.save(bigPath, "JPG", 85);
        const QImage t = makeThumbnail(bigPath, 64);
        CHECK(!t.isNull() && t.width() == 64 && t.height() == 48);
        CHECK(makeThumbnail(tmp.path() + "/nothing.jpg", 64).isNull());

        QTemporaryDir cacheDir;
        ThumbnailService svc(64);
        svc.setCacheDir(cacheDir.path());
        QStringList ready;
        QObject::connect(&svc, &ThumbnailService::ready, [&](const QString& p, const QImage& im) { if (!im.isNull()) ready << p; });
        svc.request(bigPath);
        svc.request(bigPath);  // merged
        waitFor([&] { return !ready.isEmpty(); });
        CHECK(ready.size() == 1);
        CHECK(QFile::exists(ThumbnailService::cacheFileFor(cacheDir.path(), bigPath, 64)));
        ThumbnailService svc2(64);
        svc2.setCacheDir(cacheDir.path());
        QImage fromDisk;
        QObject::connect(&svc2, &ThumbnailService::ready, [&](const QString&, const QImage& im) { fromDisk = im; });
        svc2.request(bigPath);
        waitFor([&] { return !fromDisk.isNull(); });
        CHECK(fromDisk.size() == QSize(64, 48));

        // timings: scaled JPEG decode vs full decode, cache hit vs cold load
        QElapsedTimer tm;
        tm.start();
        QImageReader full(bigPath);
        QImage fullImg = full.read();
        const qint64 fullMs = tm.elapsed();
        tm.restart();
        makeThumbnail(bigPath, 64);
        const qint64 thumbMs = tm.elapsed();
        ImageCache cache;
        ImageLoader loader(&cache);
        bool done = false;
        QObject::connect(&loader, &ImageLoader::loaded, [&](const QString&, int, const QImage&, const QString&) { done = true; });
        tm.restart();
        loader.request(bigPath, 1);
        waitFor([&] { return done; });
        const qint64 coldUs = tm.nsecsElapsed() / 1000;
        done = false;
        tm.restart();
        loader.request(bigPath, 2);
        waitFor([&] { return done; });
        const qint64 warmUs = tm.nsecsElapsed() / 1000;
        std::printf("12 MP JPEG: full decode %lld ms, 64 px thumbnail %lld ms, loader cold %lld us, loader cached %lld us\n",
                    (long long)fullMs, (long long)thumbMs, (long long)coldUs, (long long)warmUs);
        CHECK(thumbMs * 10 < fullMs * 7);  // scaled decode is clearly cheaper than a full decode
        CHECK(warmUs * 5 < coldUs);
    }

    // 4. Jobs: progress, success, failure, cancellation, exceptions.
    {
        JobRunner job;
        QVector<int> prog;
        QObject::connect(&job, &JobRunner::progress, [&](int d, int) { prog << d; });
        bool ok = false, cancelled = true;
        QString err;
        QObject::connect(&job, &JobRunner::finished, [&](bool o, const QString& e, bool c) { ok = o; err = e; cancelled = c; });
        job.start([](const JobRunner::Progress& p, QString*) {
            for (int i = 0; i <= 100; ++i) { if (!p(i, 100)) return false; QThread::msleep(2); }
            return true;
        });
        waitFor([&] { return !job.isRunning(); });
        CHECK(ok && !cancelled && !prog.isEmpty() && prog.last() == 100);
        for (int i = 1; i < prog.size(); ++i) CHECK(prog[i] >= prog[i - 1]);

        job.start([](const JobRunner::Progress& p, QString* e) { p(1, 2); *e = "disk full"; return false; });
        waitFor([&] { return !job.isRunning(); });
        CHECK(!ok && err == "disk full" && !cancelled);

        job.start([](const JobRunner::Progress& p, QString*) { for (;;) { if (!p(1, 2)) return false; QThread::msleep(5); } });
        QTimer::singleShot(100, [&] { job.cancel(); });
        waitFor([&] { return !job.isRunning(); });
        CHECK(!ok && cancelled);

        job.start([](const JobRunner::Progress&, QString*) -> bool { throw std::runtime_error("boom"); });
        waitFor([&] { return !job.isRunning(); });
        CHECK(!ok && err.contains("boom"));
    }

    // 5. Project scale: scanning and labeling bookkeeping on a few thousand files stays fast.
    {
        QTemporaryDir big;
        QImage tiny(32, 32, QImage::Format_RGB32);
        tiny.fill(Qt::gray);
        const int N = 3000;
        for (int i = 0; i < N; ++i) tiny.save(QString("%1/img%2.png").arg(big.path()).arg(i, 5, 10, QChar('0')));
        Project p;
        QElapsedTimer tm;
        tm.start();
        CHECK(p.openDir(big.path()));
        const qint64 openMs = tm.elapsed();
        CHECK(p.images.size() == N);
        CHECK(p.images[1].endsWith("img00001.png") && p.images[N - 1].endsWith("img02999.png"));  // natural order
        tm.restart();
        int labeled = 0;
        for (const QString& im : p.images) labeled += p.hasLabels(im);
        std::printf("%d images: openDir %lld ms, hasLabels over all %lld ms\n", N, (long long)openMs, (long long)tm.elapsed());
        CHECK(labeled == 0 && openMs < 3000);
    }
    std::printf(failures ? "scale tests FAILED\n" : "scale tests ok\n");
    return failures ? 1 : 0;
}
