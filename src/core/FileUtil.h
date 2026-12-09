#pragma once
#include <QByteArray>
#include <QString>

namespace lablee {

// Writes through a temporary file in the same directory and renames it over the target, so a crash or a full disk
// leaves either the complete old file or the complete new file, never a truncated one. Creates parent directories.
bool writeFileAtomic(const QString& path, const QByteArray& data, QString* err = nullptr);

QByteArray sha256Hex(const QByteArray& data);
QByteArray sha256HexOfFile(const QString& path);  // empty when the file cannot be read

}  // namespace lablee
