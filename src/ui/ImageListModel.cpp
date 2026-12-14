#include "ImageListModel.h"

#include <QApplication>
#include <QFileInfo>
#include <QIcon>
#include <QPainter>
#include <QPointer>
#include <QRunnable>
#include <QThreadPool>

#include "Theme.h"

namespace lablee {

static QThreadPool* countPool() {
    static QThreadPool* pool = [] { auto* p = new QThreadPool; p->setMaxThreadCount(2); return p; }();
    return pool;
}

ImageListModel::ImageListModel(const Project* project, ThumbnailService* thumbs, QObject* parent)
    : QAbstractListModel(parent), p_(project), thumbs_(thumbs) {
    connect(thumbs_, &ThumbnailService::ready, this, &ImageListModel::setThumbnail);
    const int s = thumbs_->size();
    placeholder_ = QPixmap(s, s);
    placeholder_.fill(Qt::transparent);
}

int ImageListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return filter_ == Filter::All ? int(p_->images.size()) : int(visible_.size());
}

int ImageListModel::imageForRow(int row) const {
    if (row < 0 || row >= rowCount()) return -1;
    return filter_ == Filter::All ? row : visible_[row];
}

QModelIndex ImageListModel::indexForImage(int image) const {
    if (image < 0 || image >= p_->images.size()) return {};
    if (filter_ == Filter::All) return index(image);
    const auto it = std::lower_bound(visible_.begin(), visible_.end(), image);
    return (it != visible_.end() && *it == image) ? index(int(it - visible_.begin())) : QModelIndex();
}

int ImageListModel::step(int from, int dir) const {
    const int n = int(p_->images.size());
    if (filter_ == Filter::All) {
        const int j = from + dir;
        return (j >= 0 && j < n) ? j : -1;
    }
    if (dir > 0) {
        const auto it = std::upper_bound(visible_.begin(), visible_.end(), from);
        return it == visible_.end() ? -1 : *it;
    }
    const auto it = std::lower_bound(visible_.begin(), visible_.end(), from);
    return it == visible_.begin() ? -1 : *(it - 1);
}

bool ImageListModel::isLabeled(int image) const {
    auto it = labeled_.find(image);
    if (it == labeled_.end()) it = labeled_.insert(image, p_->hasLabels(p_->images[image]));
    return it.value();
}

void ImageListModel::requestCount(int image) const {
    if (counts_.contains(image) || pending_.contains(image)) return;
    pending_.insert(image);
    const LabelLocator loc = p_->locator();
    const QString path = p_->images[image];
    const int gen = generation_;
    QPointer<ImageListModel> self(const_cast<ImageListModel*>(this));
    countPool()->start(QRunnable::create([self, loc, path, image, gen] {
        const LabelStatus st = loc.status(path, true);
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, image, gen, st] { if (self) self->setCount(image, gen, st.hasFiles ? st.count : -1); }, Qt::QueuedConnection);
    }));
}

void ImageListModel::setCount(int image, int generation, int count) {
    if (generation != generation_ || image >= p_->images.size()) return;
    pending_.remove(image);
    counts_[image] = count;
    const QModelIndex ix = indexForImage(image);
    if (ix.isValid()) emit dataChanged(ix, ix, {StatusTextRole});
}

QVariant ImageListModel::data(const QModelIndex& index, int role) const {
    const int image = imageForRow(index.row());
    if (image < 0) return {};
    const QString& path = p_->images[image];
    switch (role) {
        case Qt::DisplayRole: return QFileInfo(path).fileName();
        case Qt::ToolTipRole: return path;
        case LabeledRole: return isLabeled(image);
        case StatusTextRole: {
            if (!isLabeled(image)) return tr("not labeled");
            requestCount(image);
            const auto it = counts_.constFind(image);
            if (it == counts_.constEnd() || it.value() < 0) return tr("labeled");
            if (it.value() == 0) return tr("background");
            return it.value() == 1 ? tr("1 object") : tr("%1 objects").arg(it.value());
        }
        case Qt::DecorationRole: {
            auto it = pixmaps_.constFind(path);
            if (it != pixmaps_.constEnd()) return QIcon(*it);
            if (!requested_.contains(path)) {
                requested_.insert(path);
                thumbs_->request(path);
            }
            return QIcon(placeholder_);
        }
        default: return {};
    }
}

void ImageListModel::rebuild() {
    beginResetModel();
    visible_.clear();
    if (filter_ != Filter::All) {
        for (int i = 0; i < p_->images.size(); ++i) {
            bool keep = false;
            switch (filter_) {
                case Filter::NotLabeled: keep = !isLabeled(i); break;
                case Filter::Labeled: keep = isLabeled(i); break;
                case Filter::Problems: keep = problems_.contains(p_->images[i]); break;
                default: break;
            }
            if (keep) visible_.push_back(i);
        }
    }
    endResetModel();
}

void ImageListModel::reload() {
    ++generation_;
    labeled_.clear();
    counts_.clear();
    pending_.clear();
    requested_.clear();
    rowOf_.clear();
    for (int i = 0; i < p_->images.size(); ++i) rowOf_[p_->images[i]] = i;
    rebuild();
}

void ImageListModel::setFilter(Filter f) {
    if (f == filter_) return;
    filter_ = f;
    labeled_.clear();  // a fresh look at the disk: other tools may have added or removed labels
    rebuild();
}

void ImageListModel::setProblemImages(const QSet<QString>& paths) {
    problems_ = paths;
    problemsKnown_ = true;
    if (filter_ == Filter::Problems) rebuild();
}

void ImageListModel::imageChanged(int image) {
    labeled_.remove(image);
    counts_.remove(image);
    pending_.remove(image);
    const QModelIndex ix = indexForImage(image);
    if (ix.isValid()) emit dataChanged(ix, ix, {StatusTextRole, LabeledRole});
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
    const QModelIndex ix = indexForImage(rowOf_.value(path));
    if (ix.isValid()) emit dataChanged(ix, ix, {Qt::DecorationRole});
}

// ---------------------------------------------------------------- delegate

void ImageItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QWidget* w = option.widget;
    QStyle* style = w ? w->style() : QApplication::style();
    opt.text.clear();
    opt.icon = QIcon();
    style->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, w);  // selection and hover background

    const QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
    const int s = opt.decorationSize.height() > 0 ? opt.decorationSize.height() : 56;
    const QRect ir(opt.rect.left() + 4, opt.rect.top() + (opt.rect.height() - s) / 2, s, s);
    icon.paint(painter, ir);

    const bool selected = opt.state & QStyle::State_Selected;
    const bool labeled = index.data(ImageListModel::LabeledRole).toBool();
    const Theme::Colors& c = Theme::instance().colors();
    const QColor nameColor = selected ? opt.palette.color(QPalette::HighlightedText) : opt.palette.color(QPalette::Text);
    const QColor statusColor = selected ? opt.palette.color(QPalette::HighlightedText) : (labeled ? c.primaryText : c.muted);

    const int tx = ir.right() + 10, tw = opt.rect.right() - tx - 6;
    QFont small = opt.font;
    small.setPointSizeF(opt.font.pointSizeF() * 0.9);
    const QFontMetrics fm(opt.font), sm(small);
    const int blockH = fm.height() + 2 + sm.height();
    const int top = opt.rect.top() + (opt.rect.height() - blockH) / 2;
    painter->save();
    painter->setFont(opt.font);
    painter->setPen(nameColor);
    painter->drawText(QRect(tx, top, tw, fm.height()), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideMiddle, tw));
    painter->setFont(small);
    painter->setPen(statusColor);
    painter->drawText(QRect(tx, top + fm.height() + 2, tw, sm.height()), Qt::AlignLeft | Qt::AlignVCenter, index.data(ImageListModel::StatusTextRole).toString());
    painter->restore();
}

QSize ImageItemDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const {
    const int s = option.decorationSize.height() > 0 ? option.decorationSize.height() : 56;
    return QSize(option.rect.width(), s + 8);
}

}  // namespace lablee
