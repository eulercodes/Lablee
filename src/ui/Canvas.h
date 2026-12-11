#pragma once
#include <QImage>
#include <QPushButton>
#include <QWidget>

#include "core/Annotation.h"

namespace lablee {

class Canvas : public QWidget {
    Q_OBJECT
public:
    enum class Tool { Select, Box, Oriented, Polygon, Cuboid };

    explicit Canvas(QWidget* parent = nullptr);

    void setImage(const QImage& img);
    void setDoc(ImageDoc* doc);
    void setLabels(const LabelSet* ls) { labels_ = ls; update(); }
    void setCurrentClass(int c) { cls_ = c; }
    void setEmptyHint(const QString& t) { hint_ = t; updateEmptyState(); update(); }
    void setTool(Tool t);
    Tool tool() const { return tool_; }
    int selected() const { return sel_; }
    void select(int idx);
    void selectNext(int dir);
    void setFill(bool on) { fill_ = on; update(); }
    void setShowLabels(bool on) { showLabels_ = on; update(); }
    double zoom() const { return scale_; }
    bool hasImage() const { return !img_.isNull(); }
    bool canUndo() const { return !undo_.isEmpty(); }
    bool canRedo() const { return !redo_.isEmpty(); }
    void clearHistory();
    bool creating() const { return stage_ > 0 || drag_ == Drag::Create || !draft_.isEmpty(); }

public slots:
    void zoomIn() { zoomAt(1.25, rect().center()); }
    void zoomOut() { zoomAt(0.8, rect().center()); }
    void fit();
    void actualSize();
    void undo();
    void redo();
    void removeSelected();
    void duplicateSelected();
    void toggleDifficult();
    void setClassOfSelected(int cls);
    void cancel();
    void finish();

signals:
    void modified();
    void selectionChanged(int idx);
    void cursorMoved(const QPointF& imagePos);
    void zoomChanged(double scale);
    void historyChanged();
    void classRequired();          // a shape was drawn but the project has no class to give it
    void openFolderRequested();    // the empty-state button was pressed

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void leaveEvent(QEvent*) override;
    void enterEvent(QEnterEvent*) override;

private:
    enum class Drag { None, Pan, Create, MoveShape, MoveHandle };

    QPointF toImg(const QPointF& w) const { return (w - off_) / scale_; }
    QPointF toWid(const QPointF& i) const { return i * scale_ + off_; }
    QRectF imgRect() const { return QRectF(0, 0, img_.width(), img_.height()); }
    QPointF clampImg(const QPointF& p) const;
    void zoomAt(double f, const QPointF& anchorWidget);
    QVector<QPointF> handlesFor(const Annotation& a) const;
    int hitHandle(const Annotation& a, const QPointF& w) const;
    int hitShape(const QPointF& img) const;
    void applyHandle(Annotation& a, int h, const QPointF& pos);
    void pushUndo();
    void commit(const Annotation& a);
    void finishPolygon();
    Annotation makeCuboid(const QRectF& front, const QPointF& offset) const;
    void drawShape(QPainter& p, const Annotation& a, bool selected, bool hovered) const;
    void drawHandles(QPainter& p, const Annotation& a) const;
    void drawDraft(QPainter& p) const;
    void updateCursor();

    QImage img_;
    ImageDoc* doc_ = nullptr;
    const LabelSet* labels_ = nullptr;
    int cls_ = 0;
    Tool tool_ = Tool::Select;
    bool fill_ = true, showLabels_ = true, fitMode_ = true;

    double scale_ = 1.0;
    QPointF off_;
    int sel_ = -1, hover_ = -1;

    Drag drag_ = Drag::None;
    QPointF pressImg_, lastImg_, lastWid_, cursor_, anchor_;
    double angle0_ = 0;
    int handle_ = -1;
    bool dragMoved_ = false;

    QVector<QPointF> draft_;
    int stage_ = 0;
    QRectF cuboidFront_;

    QVector<QVector<Annotation>> undo_, redo_;
    QString hint_;
    bool cursorInside_ = false;
    QImage watermark_;  // greyscale logo, built on first use
    QPushButton* openBtn_ = nullptr;
    void updateEmptyState();
};

}  // namespace lablee
