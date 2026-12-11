#pragma once
#include <QGuiApplication>
#include <QScreen>
#include <QSize>
#include <QWidget>

namespace lablee {

// Resizes a window to the size it wants, but never beyond 92% of the usable screen, so dialogs designed on a large
// monitor still fit a 1366x768 laptop. Scroll areas inside take over when the content is bigger.
inline void fitToScreen(QWidget* w, QSize wanted) {
    QScreen* s = w->screen() ? w->screen() : QGuiApplication::primaryScreen();
    const QSize avail = s ? s->availableGeometry().size() : QSize(1280, 720);
    w->resize(wanted.boundedTo(QSize(int(avail.width() * 0.92), int(avail.height() * 0.92))));
}

}  // namespace lablee
