#pragma once
#include <QAbstractListModel>
#include <QHash>
#include <QPixmap>
#include <QSet>
#include <QStyledItemDelegate>

#include "core/Project.h"
#include "core/Thumbnails.h"

namespace lablee {

// Virtual list of the project's images: rows are created on demand by the view, so a folder with hundreds of
// thousands of images costs nothing until it is scrolled. Thumbnails and annotation counts are requested only for
// rows that get painted, on background threads.
class ImageListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum class Filter { All, NotLabeled, Labeled, Problems };
    enum Roles { StatusTextRole = Qt::UserRole + 1, LabeledRole };

    ImageListModel(const Project* project, ThumbnailService* thumbs, QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;

    void reload();  // the project's image list changed
    void setFilter(Filter f);
    Filter filter() const { return filter_; }
    void setProblemImages(const QSet<QString>& paths);
    bool hasProblemData() const { return problemsKnown_; }
    int totalCount() const { return int(p_->images.size()); }
    int visibleCount() const { return rowCount(); }

    QModelIndex indexForImage(int image) const;  // invalid when the filter hides it
    int imageForRow(int row) const;
    int step(int fromImage, int dir) const;      // next shown image after/before fromImage, -1 when there is none
    void imageChanged(int image);                // its labels were saved: refresh status and count

private slots:
    void setThumbnail(const QString& path, const QImage& image);

private:
    void rebuild();
    bool isLabeled(int image) const;
    void requestCount(int image) const;
    void setCount(int image, int generation, int count);

    const Project* p_;
    ThumbnailService* thumbs_;
    Filter filter_ = Filter::All;
    QVector<int> visible_;  // image indexes shown when a filter is active
    QSet<QString> problems_;
    bool problemsKnown_ = false;
    int generation_ = 0;
    mutable QHash<int, bool> labeled_;
    mutable QHash<int, int> counts_;
    mutable QSet<int> pending_;
    mutable QHash<QString, QPixmap> pixmaps_;
    mutable QSet<QString> requested_;
    QHash<QString, int> rowOf_;  // path -> image index
    QPixmap placeholder_;
};

// Icon, file name, and a second line with the annotation status ("3 objects", "background", "not labeled").
class ImageItemDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

}  // namespace lablee
