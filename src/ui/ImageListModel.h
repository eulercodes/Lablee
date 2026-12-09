#pragma once
#include <QAbstractListModel>
#include <QHash>
#include <QPixmap>
#include <QSet>

#include "core/Project.h"
#include "core/Thumbnails.h"

namespace lablee {

// Virtual list of the project's images: rows are created on demand by the view, so a folder with hundreds of
// thousands of images costs nothing until it is scrolled. Thumbnails are requested only for rows that get painted.
class ImageListModel : public QAbstractListModel {
    Q_OBJECT
public:
    ImageListModel(const Project* project, ThumbnailService* thumbs, QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    void reload();
    void labelsChanged(int row);

private slots:
    void setThumbnail(const QString& path, const QImage& image);

private:
    const Project* p_;
    ThumbnailService* thumbs_;
    mutable QHash<int, bool> labeled_;
    mutable QHash<QString, QPixmap> pixmaps_;
    mutable QSet<QString> requested_;
    QHash<QString, int> rowOf_;
    QPixmap placeholder_;
};

}  // namespace lablee
