#include "FileUtil.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace lablee {

bool writeFileAtomic(const QString& path, const QByteArray& data, QString* err) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (err) *err = "Cannot create directory for " + path;
        return false;
    }
    QSaveFile f(path);
    f.setDirectWriteFallback(false);  // never fall back to truncating the target in place
    if (!f.open(QIODevice::WriteOnly)) {
        if (err) *err = path + ": " + f.errorString();
        return false;
    }
    if (f.write(data) != data.size() || !f.commit()) {
        if (err) *err = path + ": " + f.errorString();
        return false;
    }
    return true;
}

QByteArray sha256Hex(const QByteArray& data) { return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex(); }

QByteArray sha256HexOfFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!h.addData(&f)) return {};
    return h.result().toHex();
}

}  // namespace lablee
