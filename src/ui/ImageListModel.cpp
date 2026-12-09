#include "ImageListModel.h"

#include <QBrush>
#include <QFileInfo>
#include <QIcon>
#include <QPainter>

#include "Theme.h"

namespace lablee {

ImageListModel::ImageListModel(const Project* project, ThumbnailService* thumbs, QObject* parent)
    : QAbstractListModel(parent), p_(project), thumbs_(thumbs) {
    connect(thumbs_, &ThumbnailService::ready, this, &ImageListModel::setThumbnail);
    const int s = thumbs_->size();
    placeholder_ = QPixmap(s, s);
    placeholder_.fill(Qt::transparent);
}

int ImageListModel::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : int(p_->images.size()); }

QVariant ImageListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= p_->images.size()) return {};
    const QString& path = p_->images[index.row()];
    switch (role) {
        case Qt::DisplayRole: return QFileInfo(path).fileName();
        case Qt::ToolTipRole: return path;
        case Qt::DecorationRole: {
            auto it = pixmaps_.constFind(path);
            if (it != pixmaps_.constEnd()) return QIcon(*it);
            if (!requested_.contains(path)) {
                requested_.insert(path);
                thumbs_->request(path);
            }
            return QIcon(placeholder_);
        }
        case Qt::ForegroundRole: {
            auto it = labeled_.find(index.row());
            if (it == labeled_.end()) it = labeled_.insert(index.row(), p_->hasLabels(path));
            return it.value() ? QVariant(QBrush(Theme::instance().colors().primaryText)) : QVariant();
        }
        default: return {};
    }
}

void ImageListModel::reload() {
    beginResetModel();
    labeled_.clear();
    requested_.clear();
    rowOf_.clear();
    for (int i = 0; i < p_->images.size(); ++i) rowOf_[p_->images[i]] = i;
    endResetModel();
}

void ImageListModel::labelsChanged(int row) {
    labeled_.remove(row);
    emit dataChanged(index(row), index(row), {Qt::ForegroundRole});
}

void ImageListModel::setThumbnail(const QString& path, const QImage& image) {
    if (image.isNull() || !rowOf_.contains(path)) return;
    if (pixmaps_.size() > 4000) { pixmaps_.clear(); requested_.clear(); }  // bounded memory; visible rows re-request
    const int s = thumbs_->size();
    QPixmap box(s, s);
    box.fill(Qt::transparent);
    QPainter p(&box);
    p.drawImage((s - image.width()) / 2, (s - image.height()) / 2, image);
    p.end();
    pixmaps_[path] = box;
    const int row = rowOf_.value(path);
    emit dataChanged(index(row), index(row), {Qt::DecorationRole});
}

}  // namespace lablee
