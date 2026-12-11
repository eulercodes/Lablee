#include "Canvas.h"

#include <QEnterEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <algorithm>
#include <cmath>

namespace lablee {

static constexpr double kHandleHit = 9.0;

Canvas::Canvas(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(320, 240);
    openBtn_ = new QPushButton(tr("Open folder..."), this);
    openBtn_->setDefault(true);  // styled as the primary action by the theme
    openBtn_->setCursor(Qt::PointingHandCursor);
    connect(openBtn_, &QPushButton::clicked, this, &Canvas::openFolderRequested);
    updateEmptyState();
}

void Canvas::updateEmptyState() {
    openBtn_->setVisible(img_.isNull());
    if (img_.isNull()) {
        const int side = std::max(96, int(std::min(width(), height()) * 0.42));
        const int bottom = height() / 2 - side / 2 - 18 + side;
        openBtn_->adjustSize();
        openBtn_->move((width() - openBtn_->width()) / 2, bottom + (hint_.isEmpty() ? 16 : 52));
    }
}

void Canvas::setImage(const QImage& img) {
    img_ = img;
    updateEmptyState();
    sel_ = hover_ = -1;
    cancel();
    clearHistory();
    fit();
}

void Canvas::setDoc(ImageDoc* doc) {
    doc_ = doc;
    sel_ = hover_ = -1;
    update();
}

void Canvas::setTool(Tool t) {
    cancel();
    tool_ = t;
    if (t != Tool::Select) select(-1);
    updateCursor();
    update();
}

void Canvas::select(int idx) {
    if (idx == sel_) return;
    sel_ = idx;
    emit selectionChanged(idx);
    update();
}

void Canvas::selectNext(int dir) {
    if (!doc_ || doc_->items.isEmpty()) return;
    const int n = doc_->items.size();
    select(sel_ < 0 ? (dir > 0 ? 0 : n - 1) : (sel_ + dir + n) % n);
}

void Canvas::clearHistory() {
    undo_.clear();
    redo_.clear();
    emit historyChanged();
}

QPointF Canvas::clampImg(const QPointF& p) const {
    return QPointF(std::clamp(p.x(), 0.0, double(img_.width())), std::clamp(p.y(), 0.0, double(img_.height())));
}

// ---------------------------------------------------------------- view

void Canvas::fit() {
    if (img_.isNull()) return;
    const double m = 16;
    scale_ = std::clamp(std::min((width() - 2 * m) / img_.width(), (height() - 2 * m) / img_.height()), 0.02, 64.0);
    off_ = QPointF((width() - img_.width() * scale_) / 2, (height() - img_.height() * scale_) / 2);
    fitMode_ = true;
    update();
    emit zoomChanged(scale_);
}

void Canvas::actualSize() {
    zoomAt(1.0 / scale_, rect().center());
}

void Canvas::zoomAt(double f, const QPointF& anchor) {
    if (img_.isNull()) return;
    const double ns = std::clamp(scale_ * f, 0.02, 64.0);
    off_ = anchor - (anchor - off_) * (ns / scale_);
    scale_ = ns;
    fitMode_ = false;
    update();
    emit zoomChanged(scale_);
}

void Canvas::resizeEvent(QResizeEvent*) {
    updateEmptyState();
    if (fitMode_) fit();
}

void Canvas::wheelEvent(QWheelEvent* e) {
    zoomAt(std::pow(1.0015, e->angleDelta().y()), e->position());
}

void Canvas::leaveEvent(QEvent*) {
    hover_ = -1;
    cursorInside_ = false;
    update();
}

void Canvas::enterEvent(QEnterEvent*) {
    cursorInside_ = true;
    update();
}

void Canvas::updateCursor() {
    setCursor(tool_ == Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
}

// ---------------------------------------------------------------- history / editing

void Canvas::pushUndo() {
    if (!doc_) return;
    undo_.push_back(doc_->items);
    if (undo_.size() > 100) undo_.pop_front();
    redo_.clear();
    emit historyChanged();
}

void Canvas::undo() {
    if (!doc_ || undo_.isEmpty()) return;
    redo_.push_back(doc_->items);
    doc_->items = undo_.takeLast();
    sel_ = -1;
    emit selectionChanged(-1);
    emit historyChanged();
    emit modified();
    update();
}

void Canvas::redo() {
    if (!doc_ || redo_.isEmpty()) return;
    undo_.push_back(doc_->items);
    doc_->items = redo_.takeLast();
    sel_ = -1;
    emit selectionChanged(-1);
    emit historyChanged();
    emit modified();
    update();
}

void Canvas::commit(const Annotation& a) {
    if (!doc_) return;
    if (labels_ && labels_->names.isEmpty()) {  // never create shapes with a class that does not exist
        emit classRequired();
        return;
    }
    pushUndo();
    doc_->items << a;
    emit modified();
    update();
}

void Canvas::removeSelected() {
    if (!doc_ || sel_ < 0 || sel_ >= doc_->items.size()) return;
    pushUndo();
    doc_->items.remove(sel_);
    sel_ = -1;
    emit selectionChanged(-1);
    emit modified();
    update();
}

void Canvas::duplicateSelected() {
    if (!doc_ || sel_ < 0 || sel_ >= doc_->items.size()) return;
    pushUndo();
    Annotation a = doc_->items[sel_];
    a.translate(QPointF(12, 12) / scale_, imgRect());
    doc_->items << a;
    sel_ = doc_->items.size() - 1;
    emit selectionChanged(sel_);
    emit modified();
    update();
}

void Canvas::toggleDifficult() {
    if (!doc_ || sel_ < 0 || sel_ >= doc_->items.size()) return;
    pushUndo();
    doc_->items[sel_].difficult = !doc_->items[sel_].difficult;
    emit modified();
    update();
}

void Canvas::setClassOfSelected(int cls) {
    if (!doc_ || sel_ < 0 || sel_ >= doc_->items.size() || doc_->items[sel_].classId == cls) return;
    pushUndo();
    doc_->items[sel_].classId = cls;
    emit modified();
    update();
}

void Canvas::cancel() {
    draft_.clear();
    stage_ = 0;
    if (drag_ == Drag::Create) drag_ = Drag::None;
    update();
}

void Canvas::finish() {
    if (tool_ == Tool::Polygon) finishPolygon();
}

void Canvas::finishPolygon() {
    QVector<QPointF> p;
    for (const QPointF& q : draft_)
        if (p.isEmpty() || std::hypot(q.x() - p.last().x(), q.y() - p.last().y()) * scale_ > 2.0) p << q;
    if (p.size() >= 3) commit(Annotation::polygon(cls_, p));
    draft_.clear();
    update();
}

Annotation Canvas::makeCuboid(const QRectF& f, const QPointF& d) const {
    QVector<QPointF> pts = {f.topLeft(), f.topRight(), f.bottomRight(), f.bottomLeft()};
    for (int i = 0; i < 4; ++i) pts << pts[i] + d;
    Annotation a = Annotation::cuboid(cls_, pts);
    a.clampTo(imgRect());
    return a;
}

// ---------------------------------------------------------------- hit testing

QVector<QPointF> Canvas::handlesFor(const Annotation& a) const {
    switch (a.type) {
        case ShapeType::Box: {
            const QRectF r = a.bounds();
            return {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()};
        }
        case ShapeType::OrientedBox: {
            QVector<QPointF> h = a.pts;
            const Obb o = a.obb();
            const QPointF mid = (a.pts[0] + a.pts[1]) / 2.0;
            QPointF n = mid - o.center;
            const double len = std::hypot(n.x(), n.y());
            if (len > 1e-6) n /= len;
            h << mid + n * (26.0 / scale_);
            return h;
        }
        default: return a.pts;
    }
}

int Canvas::hitHandle(const Annotation& a, const QPointF& w) const {
    const QVector<QPointF> h = handlesFor(a);
    for (int i = 0; i < h.size(); ++i) {
        const QPointF d = toWid(h[i]) - w;
        if (std::hypot(d.x(), d.y()) <= kHandleHit) return i;
    }
    return -1;
}

int Canvas::hitShape(const QPointF& img) const {
    if (!doc_) return -1;
    int best = -1;
    double bestArea = 0;
    for (int i = doc_->items.size() - 1; i >= 0; --i) {
        const Annotation& a = doc_->items[i];
        if (!a.contains(img)) continue;
        const double ar = a.area();
        if (best < 0 || ar < bestArea) { best = i; bestArea = ar; }
    }
    return best;
}

void Canvas::applyHandle(Annotation& a, int h, const QPointF& pos) {
    const QPointF p = clampImg(pos);
    switch (a.type) {
        case ShapeType::Box:
            a.pts = {anchor_, p};
            break;
        case ShapeType::OrientedBox: {
            if (h == 4) {
                Obb o = a.obb();
                o.angle = std::atan2(p.y() - o.center.y(), p.x() - o.center.x()) + M_PI / 2;
                a.setObb(o);
            } else {
                const QPointF u(std::cos(angle0_), std::sin(angle0_)), v(-u.y(), u.x());
                const QPointF d = pos - anchor_;
                const double lw = d.x() * u.x() + d.y() * u.y();
                const double lh = d.x() * v.x() + d.y() * v.y();
                a.setObb({anchor_ + (u * lw + v * lh) / 2.0, std::abs(lw), std::abs(lh), angle0_});
            }
            break;
        }
        default:
            if (h >= 0 && h < a.pts.size()) a.pts[h] = p;
    }
}

// ---------------------------------------------------------------- mouse

void Canvas::mousePressEvent(QMouseEvent* e) {
    if (img_.isNull() || !doc_) return;
    const QPointF w = e->position(), pos = toImg(w);
    lastWid_ = w;
    lastImg_ = pos;

    if (e->button() == Qt::MiddleButton || (e->button() == Qt::LeftButton && (e->modifiers() & Qt::AltModifier))) {
        drag_ = Drag::Pan;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (e->button() == Qt::RightButton) {
        if (creating()) { cancel(); return; }
        if (tool_ == Tool::Select && sel_ >= 0) {
            Annotation& a = doc_->items[sel_];
            const int h = hitHandle(a, w);
            if (a.type == ShapeType::Polygon && h >= 0 && a.pts.size() > 3) {
                pushUndo();
                a.pts.remove(h);
                emit modified();
                update();
            }
        }
        return;
    }
    if (e->button() != Qt::LeftButton) return;

    const QPointF cp = clampImg(pos);
    switch (tool_) {
        case Tool::Select: {
            if (sel_ >= 0 && sel_ < doc_->items.size()) {
                Annotation& a = doc_->items[sel_];
                // Ctrl+click on a polygon edge inserts a vertex.
                if (a.type == ShapeType::Polygon && (e->modifiers() & Qt::ControlModifier)) {
                    for (int i = 0; i < a.pts.size(); ++i) {
                        const QPointF A = toWid(a.pts[i]), B = toWid(a.pts[(i + 1) % a.pts.size()]);
                        const QPointF ab = B - A;
                        const double l2 = ab.x() * ab.x() + ab.y() * ab.y();
                        const double t = l2 > 0 ? std::clamp(((w - A).x() * ab.x() + (w - A).y() * ab.y()) / l2, 0.0, 1.0) : 0;
                        const QPointF d = A + ab * t - w;
                        if (std::hypot(d.x(), d.y()) < kHandleHit) {
                            pushUndo();
                            a.pts.insert(i + 1, cp);
                            drag_ = Drag::MoveHandle;
                            handle_ = i + 1;
                            dragMoved_ = true;
                            emit modified();
                            update();
                            return;
                        }
                    }
                }
                const int h = hitHandle(a, w);
                if (h >= 0) {
                    pushUndo();
                    drag_ = Drag::MoveHandle;
                    handle_ = h;
                    dragMoved_ = false;
                    angle0_ = a.obb().angle;
                    if (a.type == ShapeType::Box) {
                        const QRectF r = a.bounds();
                        const QPointF opp[4] = {r.bottomRight(), r.bottomLeft(), r.topLeft(), r.topRight()};
                        anchor_ = opp[h];
                    } else if (a.type == ShapeType::OrientedBox && h < 4) {
                        anchor_ = a.pts[(h + 2) % 4];
                    }
                    return;
                }
            }
            const int idx = hitShape(pos);
            select(idx);
            if (idx >= 0) { drag_ = Drag::MoveShape; dragMoved_ = false; }
            break;
        }
        case Tool::Box:
            drag_ = Drag::Create;
            pressImg_ = cp;
            cursor_ = cp;
            break;
        case Tool::Oriented:
            draft_ << cp;
            stage_ = int(draft_.size());
            if (draft_.size() == 3) {  // third click defines the width
                const QPointF d = draft_[1] - draft_[0];
                const double len = std::hypot(d.x(), d.y());
                if (len > 2) {
                    const QPointF u = d / len, v(-u.y(), u.x());
                    const double wd = (draft_[2] - draft_[0]).x() * v.x() + (draft_[2] - draft_[0]).y() * v.y();
                    if (std::abs(wd) > 2)
                        commit(Annotation::oriented(cls_, {(draft_[0] + draft_[1]) / 2.0 + v * (wd / 2), len, std::abs(wd), std::atan2(u.y(), u.x())}));
                }
                cancel();
            }
            break;
        case Tool::Polygon:
            if (draft_.size() >= 3) {
                const QPointF d = toWid(draft_[0]) - w;
                if (std::hypot(d.x(), d.y()) < kHandleHit) { finishPolygon(); break; }
            }
            draft_ << cp;
            stage_ = 1;
            break;
        case Tool::Cuboid:
            if (stage_ == 2) {  // second step: choose depth
                commit(makeCuboid(cuboidFront_, cp - cuboidFront_.topRight()));
                cancel();
            } else {
                drag_ = Drag::Create;
                pressImg_ = cp;
                cursor_ = cp;
            }
            break;
    }
    update();
}

void Canvas::mouseMoveEvent(QMouseEvent* e) {
    if (img_.isNull()) return;
    const QPointF w = e->position(), pos = toImg(w);
    cursor_ = clampImg(pos);
    emit cursorMoved(pos);

    switch (drag_) {
        case Drag::Pan:
            off_ += w - lastWid_;
            fitMode_ = false;
            break;
        case Drag::MoveShape:
            if (sel_ >= 0 && sel_ < doc_->items.size()) {
                if (!dragMoved_) { pushUndo(); dragMoved_ = true; }
                doc_->items[sel_].translate(pos - lastImg_, imgRect());
            }
            break;
        case Drag::MoveHandle:
            if (sel_ >= 0 && sel_ < doc_->items.size()) {
                if (!dragMoved_) dragMoved_ = true;
                applyHandle(doc_->items[sel_], handle_, pos);
            }
            break;
        default:
            if (tool_ == Tool::Select && doc_) hover_ = hitShape(pos);
    }
    lastWid_ = w;
    lastImg_ = pos;
    update();
}

void Canvas::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton && e->button() != Qt::MiddleButton) return;
    const Drag d = drag_;
    drag_ = Drag::None;
    updateCursor();
    if (!doc_) return;
    if (d == Drag::Create && tool_ == Tool::Box) {
        const QRectF r = QRectF(pressImg_, cursor_).normalized();
        if (r.width() * scale_ > 3 && r.height() * scale_ > 3) commit(Annotation::box(cls_, r));
    } else if (d == Drag::Create && tool_ == Tool::Cuboid) {
        const QRectF r = QRectF(pressImg_, cursor_).normalized();
        if (r.width() * scale_ > 3 && r.height() * scale_ > 3) { cuboidFront_ = r; stage_ = 2; }
    } else if ((d == Drag::MoveShape || d == Drag::MoveHandle) && dragMoved_) {
        if (sel_ >= 0 && sel_ < doc_->items.size()) {
            Annotation& a = doc_->items[sel_];
            if (a.type == ShapeType::Box) { const QRectF r = a.bounds(); a.pts = {r.topLeft(), r.bottomRight()}; }
        }
        emit modified();
    } else if (d == Drag::MoveHandle && !dragMoved_ && !undo_.isEmpty()) {
        undo_.pop_back();  // a click on a handle without moving is not an edit
        emit historyChanged();
    }
    update();
}

void Canvas::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && tool_ == Tool::Polygon && draft_.size() >= 3) finishPolygon();
}

// ---------------------------------------------------------------- painting

static QColor textOn(const QColor& c) { return c.lightness() > 140 ? Qt::black : Qt::white; }

void Canvas::drawShape(QPainter& p, const Annotation& a, bool selected, bool hovered) const {
    const QColor col = labels_ ? labels_->color(a.classId) : QColor(Qt::green);
    QColor fill = col;
    fill.setAlpha(selected ? 90 : (hovered ? 70 : (fill_ ? 38 : 0)));
    p.setPen(QPen(col, selected ? 2.5 : 1.8));
    p.setBrush(fill);

    auto poly = [&](const QVector<QPointF>& pts) {
        QPolygonF pg;
        for (const QPointF& q : pts) pg << toWid(q);
        return pg;
    };
    if (a.type == ShapeType::Cuboid && a.pts.size() == 8) {
        const QPolygonF front = poly(a.pts.mid(0, 4)), back = poly(a.pts.mid(4, 4));
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(back);
        for (int i = 0; i < 4; ++i) p.drawLine(toWid(a.pts[i]), toWid(a.pts[i + 4]));
        p.setBrush(fill);
        p.drawPolygon(front);
    } else if (a.type == ShapeType::Box) {
        p.drawRect(QRectF(toWid(a.bounds().topLeft()), toWid(a.bounds().bottomRight())));
    } else {
        p.drawPolygon(poly(a.pts));
    }

    if (showLabels_ && labels_) {
        QString t = labels_->name(a.classId);
        if (a.difficult) t += " (d)";
        if (a.score >= 0) t += QString(" %1").arg(a.score, 0, 'f', 2);
        const QRectF b = a.bounds();
        const QFontMetrics fm(p.font());
        QRectF tr(toWid(b.topLeft()) + QPointF(0, -fm.height() - 2), QSizeF(fm.horizontalAdvance(t) + 8, fm.height() + 2));
        if (tr.top() < 0) tr.moveTop(toWid(b.topLeft()).y());
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        p.drawRect(tr);
        p.setPen(textOn(col));
        p.drawText(tr, Qt::AlignCenter, t);
    }
}

void Canvas::drawHandles(QPainter& p, const Annotation& a) const {
    const QVector<QPointF> h = handlesFor(a);
    const QColor col = labels_ ? labels_->color(a.classId) : QColor(Qt::green);
    p.setPen(QPen(col, 1.5));
    p.setBrush(Qt::white);
    for (int i = 0; i < h.size(); ++i) {
        const QPointF c = toWid(h[i]);
        if (a.type == ShapeType::OrientedBox && i == 4) {
            p.drawLine(toWid((a.pts[0] + a.pts[1]) / 2.0), c);
            p.drawEllipse(c, 5.0, 5.0);
        } else {
            p.drawRect(QRectF(c.x() - 4, c.y() - 4, 8, 8));
        }
    }
}

void Canvas::drawDraft(QPainter& p) const {
    p.setPen(QPen(labels_ ? labels_->color(cls_) : QColor(Qt::green), 2, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    if (tool_ == Tool::Box && drag_ == Drag::Create) {
        p.drawRect(QRectF(toWid(pressImg_), toWid(cursor_)));
    } else if (tool_ == Tool::Oriented && !draft_.isEmpty()) {
        if (draft_.size() == 1) {
            p.drawLine(toWid(draft_[0]), toWid(cursor_));
        } else {
            const QPointF d = draft_[1] - draft_[0];
            const double len = std::hypot(d.x(), d.y());
            if (len < 1e-6) return;
            const QPointF u = d / len, v(-u.y(), u.x());
            const double wd = (cursor_ - draft_[0]).x() * v.x() + (cursor_ - draft_[0]).y() * v.y();
            QPolygonF pg;
            pg << toWid(draft_[0]) << toWid(draft_[1]) << toWid(draft_[1] + v * wd) << toWid(draft_[0] + v * wd);
            p.drawPolygon(pg);
        }
    } else if (tool_ == Tool::Polygon && !draft_.isEmpty()) {
        QPolygonF pg;
        for (const QPointF& q : draft_) pg << toWid(q);
        pg << toWid(cursor_);
        p.drawPolyline(pg);
        p.setBrush(Qt::white);
        p.drawEllipse(toWid(draft_[0]), 5.0, 5.0);
    } else if (tool_ == Tool::Cuboid) {
        if (drag_ == Drag::Create) {
            p.drawRect(QRectF(toWid(pressImg_), toWid(cursor_)));
        } else if (stage_ == 2) {
            const Annotation a = makeCuboid(cuboidFront_, cursor_ - cuboidFront_.topRight());
            drawShape(p, a, false, false);
        }
    }
}

// Greyscale copy of the logo, used as the empty-canvas mark.
static QImage greyLogo() {
    QImage src(":/icons/app/lablee-512.png");
    src = src.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < src.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(src.scanLine(y));
        for (int x = 0; x < src.width(); ++x) {
            const int g = qGray(row[x]);
            row[x] = qRgba(g, g, g, qAlpha(row[x]));
        }
    }
    return src;
}

void Canvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), palette().color(QPalette::Window).darker(115));
    if (img_.isNull()) {
        if (watermark_.isNull()) watermark_ = greyLogo();
        const int side = std::max(96, int(std::min(width(), height()) * 0.42));
        const QRect r(width() / 2 - side / 2, height() / 2 - side / 2 - 18, side, side);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setOpacity(palette().color(QPalette::Window).lightness() < 128 ? 0.16 : 0.20);
        p.drawImage(r, watermark_);
        p.setOpacity(1.0);
        if (!hint_.isEmpty()) {
            p.setPen(palette().color(QPalette::PlaceholderText));
            p.drawText(QRect(0, r.bottom() + 12, width(), 40), Qt::AlignHCenter | Qt::AlignTop, hint_);
        }
        return;
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform, scale_ < 2.0);
    p.save();
    p.translate(off_);
    p.scale(scale_, scale_);
    p.drawImage(0, 0, img_);
    p.restore();

    p.setRenderHint(QPainter::Antialiasing);
    if (doc_) {
        for (int i = 0; i < doc_->items.size(); ++i)
            if (i != sel_) drawShape(p, doc_->items[i], false, i == hover_);
        if (sel_ >= 0 && sel_ < doc_->items.size()) {
            drawShape(p, doc_->items[sel_], true, false);
            drawHandles(p, doc_->items[sel_]);
        }
    }
    if (tool_ != Tool::Select) {
        if (cursorInside_ && drag_ != Drag::Pan) {
            // Dashed guide lines through the cursor. A dark underlay keeps them visible on bright images,
            // the light dashes keep them visible on dark ones.
            const QPointF c = toWid(cursor_);
            const QLineF h(QPointF(0, c.y()), QPointF(width(), c.y())), v(QPointF(c.x(), 0), QPointF(c.x(), height()));
            p.setRenderHint(QPainter::Antialiasing, false);
            QPen under(QColor(0, 0, 0, 110), 3, Qt::SolidLine);
            p.setPen(under);
            p.drawLine(h); p.drawLine(v);
            QPen dash(QColor(255, 255, 255, 230), 1, Qt::CustomDashLine);
            dash.setDashPattern({4, 4});
            p.setPen(dash);
            p.drawLine(h); p.drawLine(v);
            p.setRenderHint(QPainter::Antialiasing, true);
        }
        drawDraft(p);
    }
}

}  // namespace lablee
