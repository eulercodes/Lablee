// UX and theme audit. Renders the main window and every dialog in light and dark, then measures:
//   contrast       text pixels against their background, per widget (real pixels, so stylesheet and palette interplay is covered)
//   palette        contrast of every palette role pair a theme defines
//   squeezed       widgets narrower or shorter than their minimum size hint (clipped text)
//   outside        child widgets that stick out of their parent
//   hardcoded      widgets carrying their own style sheet (bypasses the theme)
//   icons          toolbar icons drawn in a color that disappears on the toolbar background, also after a runtime theme switch
//   focus          keyboard focus must change how a control looks
//   screen         dialogs must fit the smallest screen we support (1024x700 working area scaled into this platform's screen)
// Errors fail the test, warnings are printed. LABLEE_SHOT_DIR writes every rendering for a human walkthrough.
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QToolBar>
#include <QToolButton>
#include <cmath>
#include <cstdio>

#include "core/Project.h"
#include "ui/AugmentDialog.h"
#include "ui/Hotkeys.h"
#include "ui/MainWindow.h"
#include "ui/ModelsDialog.h"
#include "ui/Theme.h"
#include "ui/ValidateDialog.h"

using namespace lablee;

struct Finding { bool error; QString scenario, what; };
static QVector<Finding> findings;
static QString shotDir;

static void report(bool error, const QString& scenario, const QString& what) { findings.push_back({error, scenario, what}); }

static double lum(QRgb c) {
    auto f = [](int v) { const double s = v / 255.0; return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(qRed(c)) + 0.7152 * f(qGreen(c)) + 0.0722 * f(qBlue(c));
}
static double ratio(QRgb a, QRgb b) {
    const double la = lum(a), lb = lum(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// Background = most common color, foreground = the pixel that contrasts most with it.
static double imageContrast(const QImage& img0) {
    const QImage img = img0.convertToFormat(QImage::Format_RGB32);
    QHash<QRgb, int> hist;
    for (int y = 0; y < img.height(); ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) hist[row[x] & 0xFFF0F0F0]++;
    }
    QRgb bg = 0;
    int best = -1;
    for (auto it = hist.begin(); it != hist.end(); ++it) if (it.value() > best) { best = it.value(); bg = it.key(); }
    double worst = 1;
    for (auto it = hist.begin(); it != hist.end(); ++it) if (it.value() >= 2) worst = std::max(worst, ratio(bg, it.key()));
    return worst;
}

static QString nameOf(const QWidget* w) {
    QString t;
    if (auto* b = qobject_cast<const QAbstractButton*>(w)) t = b->text();
    else if (auto* l = qobject_cast<const QLabel*>(w)) t = l->text();
    else if (auto* e = qobject_cast<const QLineEdit*>(w)) t = e->text().isEmpty() ? e->placeholderText() : e->text();
    return QString("%1 '%2'").arg(w->metaObject()->className(), t.left(32));
}

static void checkWidgets(const QString& sc, QWidget* root) {
    for (QWidget* w : root->findChildren<QWidget*>()) {
        if (!w->isVisible() || w->width() < 4 || w->height() < 4) continue;
        const bool textual = qobject_cast<QPushButton*>(w) || qobject_cast<QCheckBox*>(w) || qobject_cast<QRadioButton*>(w) ||
                             qobject_cast<QLabel*>(w) || qobject_cast<QLineEdit*>(w) || qobject_cast<QComboBox*>(w) ||
                             qobject_cast<QSpinBox*>(w) || qobject_cast<QDoubleSpinBox*>(w) || qobject_cast<QGroupBox*>(w);
        if (auto* cb = qobject_cast<QAbstractButton*>(w); cb && (qobject_cast<QCheckBox*>(w) || qobject_cast<QRadioButton*>(w)) && cb->isEnabled()) {
            // WCAG 1.4.11: the empty box itself must be visible, not only the tick. Measure it in the unchecked state.
            const bool was = cb->isChecked();
            const QSignalBlocker blocker(cb);
            cb->setChecked(false);
            const double r = imageContrast(cb->grab(QRect(0, 0, std::min(15, cb->width()), cb->height())).toImage());
            cb->setChecked(was);
            if (r < 3.0) report(true, sc, QString("indicator of %1 is %2:1 against its background").arg(nameOf(w)).arg(r, 0, 'f', 2));
        }
        if (!w->styleSheet().isEmpty()) report(false, sc, "hardcoded style sheet on " + nameOf(w) + ": " + w->styleSheet().left(40));
        if (textual) {
            // contrast on real pixels
            if (w->isEnabled()) {
                const auto* lab = qobject_cast<QLabel*>(w);
                const bool hasText = !lab || (!lab->text().isEmpty() && lab->pixmap().isNull());
                const auto* le = qobject_cast<QLineEdit*>(w);
                if (hasText && !(le && le->text().isEmpty())) {  // empty edits show the placeholder, judged at palette level
                    const double r = imageContrast(w->grab().toImage());
                    if (r < 3.0) report(true, sc, QString("low contrast %1: %2:1").arg(nameOf(w)).arg(r, 0, 'f', 2));
                    else if (r < 4.5 && !qobject_cast<QGroupBox*>(w)) report(false, sc, QString("contrast under 4.5 %1: %2:1").arg(nameOf(w)).arg(r, 0, 'f', 2));
                }
            }
            // squeezed: smaller than what the widget itself asks for
            const QSize mh = w->minimumSizeHint();
            const bool wrapped = qobject_cast<QLabel*>(w) && static_cast<QLabel*>(w)->wordWrap();
            if (!wrapped && mh.isValid() && (w->width() + 1 < mh.width() || w->height() + 1 < mh.height()))
                report(true, sc, QString("squeezed %1: %2x%3 but needs %4x%5").arg(nameOf(w)).arg(w->width()).arg(w->height()).arg(mh.width()).arg(mh.height()));
        }
        // outside its parent (children of scroll areas are clipped by design)
        bool inScroll = false;
        for (QWidget* a = w->parentWidget(); a; a = a->parentWidget()) inScroll |= qobject_cast<QAbstractScrollArea*>(a) != nullptr;
        if (w->parentWidget() && !w->isWindow() && !inScroll) {
            const QRect pr = w->parentWidget()->rect();
            if (!pr.contains(w->geometry()) && !w->objectName().startsWith("qt_") && !qobject_cast<QMenu*>(w))
                if (w->geometry().right() > pr.right() + 2 || w->geometry().bottom() > pr.bottom() + 2)
                    report(false, sc, "extends outside parent: " + nameOf(w));
        }
    }
}

static void checkFocus(const QString& sc, QWidget* root) {
    // Keyboard focus must change the rendering of the common controls.
    int checked = 0;
    for (QWidget* w : root->findChildren<QWidget*>()) {
        if (!w->isVisible() || !w->isEnabled() || w->focusPolicy() == Qt::NoFocus) continue;
        if (!(qobject_cast<QPushButton*>(w) || qobject_cast<QCheckBox*>(w) || qobject_cast<QComboBox*>(w) || qobject_cast<QLineEdit*>(w) || qobject_cast<QToolButton*>(w))) continue;
        if (w->width() < 12 || w->height() < 12 || qobject_cast<QLineEdit*>(w->parentWidget()) || w->parentWidget()->inherits("QAbstractSpinBox")) continue;
        QWidget* win = w->window();
        win->activateWindow();
        QTest::qWait(5);
        if (QApplication::focusWidget()) QApplication::focusWidget()->clearFocus();
        win->setAttribute(Qt::WA_KeyboardFocusChange, true);  // what a real Tab press sets; without it no style draws focus rings
        const QImage before = w->grab().toImage();
        w->setFocus(Qt::TabFocusReason);
        QTest::qWait(5);
        const QImage after = w->grab().toImage();
        if (before == after) report(true, sc, "no visible keyboard focus indicator on " + nameOf(w));
        w->clearFocus();
        if (++checked >= 6) break;  // a sample per surface is enough; the rules are per class
    }
}

static void screenFit(const QString& sc, QWidget* dlg, bool checkActual = true) {
    // Actual size is judged against this platform's screen (the offscreen one is tiny, so it exercises fitToScreen).
    // Minimum size is judged against a small laptop work area: 1366x768 minus taskbar, or 1080p at 150% scaling.
    const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    if (checkActual && (dlg->width() > avail.width() || dlg->height() > avail.height()))
        report(true, sc, QString("%1x%2 exceeds the %3x%4 screen").arg(dlg->width()).arg(dlg->height()).arg(avail.width()).arg(avail.height()));
    const QSize mh = dlg->minimumSizeHint();
    if (mh.width() > 1280 || mh.height() > 680)
        report(true, sc, QString("minimum size %1x%2 does not fit a 1280x680 work area").arg(mh.width()).arg(mh.height()));
}

static void shot(const QString& sc, QWidget* w) {
    if (shotDir.isEmpty()) return;
    QDir().mkpath(shotDir);
    w->grab().save(shotDir + "/" + sc + ".png");
}

static void checkPalette(const QString& theme) {
    const QPalette p = QApplication::palette();
    struct Pair { const char* name; QPalette::ColorGroup g; QPalette::ColorRole fg, bg; double min; };
    const Pair pairs[] = {
        {"text on window", QPalette::Active, QPalette::WindowText, QPalette::Window, 4.5},
        {"text on base", QPalette::Active, QPalette::Text, QPalette::Base, 4.5},
        {"button text on button", QPalette::Active, QPalette::ButtonText, QPalette::Button, 4.5},
        {"selected text on highlight", QPalette::Active, QPalette::HighlightedText, QPalette::Highlight, 4.5},
        {"tooltip text", QPalette::Active, QPalette::ToolTipText, QPalette::ToolTipBase, 4.5},
        {"link on window", QPalette::Active, QPalette::Link, QPalette::Window, 3.5},
        {"placeholder on base", QPalette::Active, QPalette::PlaceholderText, QPalette::Base, 3.0},
        {"disabled text on window", QPalette::Disabled, QPalette::WindowText, QPalette::Window, 2.0},
        {"disabled text on base", QPalette::Disabled, QPalette::Text, QPalette::Base, 2.0},
    };
    for (const Pair& pr : pairs) {
        const double r = ratio(p.color(pr.g, pr.fg).rgb(), p.color(pr.g, pr.bg).rgb());
        if (r < pr.min) report(true, "palette-" + theme, QString("%1: %2:1, needs %3").arg(pr.name).arg(r, 0, 'f', 2).arg(pr.min));
    }
    const Theme::Colors& c = Theme::instance().colors();
    const double white = ratio(qRgb(255, 255, 255), c.primary.rgb());
    if (white < 4.5) report(false, "palette-" + theme, QString("white on primary button: %1:1").arg(white, 0, 'f', 2));
    const double pt = ratio(c.primaryText.rgb(), c.surface.rgb());
    if (pt < 4.5) report(true, "palette-" + theme, QString("primary text on surface: %1:1").arg(pt, 0, 'f', 2));
    const double mt = ratio(c.muted.rgb(), c.surface.rgb());
    if (mt < 4.5) report(true, "palette-" + theme, QString("muted text on surface: %1:1").arg(mt, 0, 'f', 2));
    const double bd = ratio(c.border.rgb(), c.bg.rgb());
    if (bd < 1.15) report(false, "palette-" + theme, QString("borders barely visible against the window: %1:1").arg(bd, 0, 'f', 2));
}

static double iconLuminance(const QIcon& ic) {
    const QImage img = ic.pixmap(22, 22).toImage().convertToFormat(QImage::Format_ARGB32);
    double sum = 0, n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QRgb c = img.pixel(x, y);
            if (qAlpha(c) > 200) { sum += lum(c); n += 1; }
        }
    return n > 0 ? sum / n : -1;
}

static void checkIcons(const QString& sc, MainWindow& w) {
    const Theme::Colors& c = Theme::instance().colors();
    int n = 0;
    for (QToolBar* tb : w.findChildren<QToolBar*>())
        for (QAction* a : tb->actions()) {
            if (a->icon().isNull() || !a->isEnabled()) continue;
            const double il = iconLuminance(a->icon());
            if (il < 0) continue;
            ++n;
            const double bgl = lum(c.bg.rgb());
            const double r = (std::max(il, bgl) + 0.05) / (std::min(il, bgl) + 0.05);
            if (r < 3.0) report(true, sc, QString("toolbar icon '%1' is %2:1 against the toolbar").arg(a->text()).arg(r, 0, 'f', 2));
        }
    if (n < 10) report(true, sc, QString("only %1 toolbar icons found").arg(n));
}

int main(int argc, char** argv) {
    QTemporaryDir cfg, data;
    qputenv("XDG_CONFIG_HOME", cfg.path().toUtf8());
    QApplication app(argc, argv);
    QApplication::setOrganizationName("LableeAudit");
    QApplication::setApplicationName("LableeAudit");
    shotDir = qEnvironmentVariable("LABLEE_SHOT_DIR");
    const QString fontFamily = qEnvironmentVariable("LABLEE_AUDIT_FONT");  // lets CI and developers try other default fonts
    if (!fontFamily.isEmpty()) { QFont f = QApplication::font(); f.setFamily(fontFamily); QApplication::setFont(f); }
    Theme::instance().init();

    // demo project with every shape type so the canvas and lists have content
    QImage img(900, 600, QImage::Format_RGB32);
    img.fill(QColor("#9bb0bd"));
    img.save(data.path() + "/a.png");
    img.save(data.path() + "/b.png");
    {
        Project p;
        p.openDir(data.path());
        p.labels.names = {"car", "person", "bike"};
        p.setTask(Task::DetectSegment);
        ImageDoc d;
        p.loadDoc(p.images[0], d);
        d.items = {Annotation::box(0, QRectF(80, 90, 220, 140)), Annotation::polygon(1, {QPointF(400, 120), QPointF(560, 140), QPointF(520, 300), QPointF(390, 260)}),
                   Annotation::oriented(2, {QPointF(250, 420), 180, 70, 0.4}), Annotation::box(0, QRectF(620, 380, 140, 120))};
        p.saveDoc(d);
    }

    for (Theme::Mode mode : {Theme::Light, Theme::Dark}) {
        Theme::instance().setMode(mode);
        const QString th = mode == Theme::Dark ? "dark" : "light";
        checkPalette(th);

        // main window: empty, then with a project and a selection
        {
            MainWindow w;
            w.resize(1280, 800);
            w.show();
            QTest::qWait(60);
            checkWidgets("main-empty-" + th, &w);
            checkIcons("main-empty-" + th, w);
            checkFocus("main-empty-" + th, &w);
            shot("main-empty-" + th, &w);
            w.openPath(data.path());
            Canvas* c = w.findChild<Canvas*>();
            for (int i = 0; i < 200 && !c->hasImage(); ++i) QTest::qWait(25);
            c->select(1);
            QTest::qWait(400);  // thumbnails and counts arrive on background threads
            checkWidgets("main-project-" + th, &w);
            checkFocus("main-project-" + th, &w);
            shot("main-project-" + th, &w);
            // small laptop window
            w.resize(1024, 640);
            QTest::qWait(60);
            checkWidgets("main-small-" + th, &w);
            shot("main-small-" + th, &w);
            if (w.minimumSizeHint().width() > 1024 || w.minimumSizeHint().height() > 640)
                report(true, "main-small-" + th, QString("window minimum size %1x%2 is larger than a 1024x640 window").arg(w.minimumSizeHint().width()).arg(w.minimumSizeHint().height()));
            // an open menu
            if (QMenu* m = w.menuBar()->actions().first()->menu()) {
                m->popup(w.mapToGlobal(QPoint(10, 20)));
                QTest::qWait(40);
                const double r = imageContrast(m->grab().toImage());
                if (r < 4.5) report(true, "menu-" + th, QString("menu text contrast %1:1").arg(r, 0, 'f', 2));
                shot("menu-file-" + th, m);
                m->hide();
            }
        }

        // dialogs
        Project proj;
        proj.openDir(data.path());
        {
            ModelsDialog d(proj.images[0], proj.labels);
            d.show();
            QTest::qWait(40);
            checkWidgets("models-" + th, &d); checkFocus("models-" + th, &d); screenFit("models-" + th, &d); shot("models-" + th, &d);
        }
        {
            AugmentDialog d(proj, proj.images[0]);
            d.show();
            QTest::qWait(40);
            checkWidgets("augment-" + th, &d); checkFocus("augment-" + th, &d); screenFit("augment-" + th, &d); shot("augment-" + th, &d);
        }
        {
            ValidateDialog d(proj);
            d.show();
            QTest::qWait(40);
            checkWidgets("validate-" + th, &d); checkFocus("validate-" + th, &d); screenFit("validate-" + th, &d); shot("validate-" + th, &d);
        }
        {
            HotkeyDialog d;
            d.show();
            QTest::qWait(40);
            checkWidgets("hotkeys-" + th, &d); screenFit("hotkeys-" + th, &d); shot("hotkeys-" + th, &d);
        }
    }

    // runtime theme switching: windows that already exist must follow, nothing may keep the old theme
    {
        Theme::instance().setMode(Theme::Light);
        MainWindow w;
        w.resize(1280, 800);
        w.show();
        w.openPath(data.path());
        Canvas* c = w.findChild<Canvas*>();
        for (int i = 0; i < 200 && !c->hasImage(); ++i) QTest::qWait(25);
        Project proj;
        proj.openDir(data.path());
        ValidateDialog vd(proj);
        vd.show();
        for (Theme::Mode m : {Theme::Dark, Theme::Light, Theme::Dark}) {
            Theme::instance().setMode(m);
            QTest::qWait(80);
            const QString th = m == Theme::Dark ? "dark" : "light";
            const QColor expectWin = Theme::instance().colors().bg;
            if (w.palette().color(QPalette::Window) != expectWin) report(true, "switch-" + th, "main window palette did not follow the theme");
            if (vd.palette().color(QPalette::Window) != expectWin) report(true, "switch-" + th, "open dialog palette did not follow the theme");
            checkIcons("switch-main-" + th, w);
            checkWidgets("switch-dialog-" + th, &vd);
            shot("switch-main-" + th, &w);
            shot("switch-validate-" + th, &vd);
        }
    }



    // The augmentation table must show every column without horizontal scrolling at the intended dialog size.
    {
        for (Theme::Mode mode : {Theme::Light, Theme::Dark}) {
            Theme::instance().setMode(mode);
            const QString th = mode == Theme::Dark ? "dark" : "light";
            Project proj;
            proj.openDir(data.path());
            AugmentDialog d(proj, proj.images[0]);
            d.resize(1240, 780);
            d.show();
            QTest::qWait(60);
            auto* t = d.findChild<QTableWidget*>();
            if (t && t->horizontalScrollBar()->isVisible()) report(true, "augment-wide-" + th, "table scrolls horizontally at 1240x780");
            if (t && t->rowCount() > 0) {
                QTableWidgetItem* it = t->item(0, 0);
                const Qt::CheckState was = it->checkState();
                it->setCheckState(Qt::Unchecked);
                QTest::qWait(20);
                const QRect rc = t->visualItemRect(it);
                const double r = imageContrast(t->viewport()->grab(QRect(rc.left(), rc.top(), 22, rc.height())).toImage());
                it->setCheckState(was);
                if (r < 3.0) report(true, "augment-wide-" + th, QString("table checkbox is %1:1 against its row").arg(r, 0, 'f', 2));
            }
            shot("augment-wide-" + th, &d);
        }
    }

    // Larger text (accessibility font scaling, or a 125% desktop): nothing may clip.
    {
        const QFont normal = QApplication::font();
        QFont bigFont = normal;
        bigFont.setPointSizeF(normal.pointSizeF() * 1.3);
        QApplication::setFont(bigFont);
        for (Theme::Mode mode : {Theme::Light, Theme::Dark}) {
            Theme::instance().setMode(mode);
            const QString th = mode == Theme::Dark ? "dark" : "light";
            Project proj;
            proj.openDir(data.path());
            { ModelsDialog d(proj.images[0], proj.labels); d.show(); QTest::qWait(40); checkWidgets("bigfont-models-" + th, &d); screenFit("bigfont-models-" + th, &d, false); shot("bigfont-models-" + th, &d); }
            { AugmentDialog d(proj, proj.images[0]); d.show(); QTest::qWait(40); checkWidgets("bigfont-augment-" + th, &d); screenFit("bigfont-augment-" + th, &d, false); shot("bigfont-augment-" + th, &d); }
            { ValidateDialog d(proj); d.show(); QTest::qWait(40); checkWidgets("bigfont-validate-" + th, &d); screenFit("bigfont-validate-" + th, &d, false); }
            { MainWindow w; w.resize(1280, 800); w.show(); QTest::qWait(60); checkWidgets("bigfont-main-" + th, &w); shot("bigfont-main-" + th, &w); }
        }
        QApplication::setFont(normal);
    }

    int errors = 0, warnings = 0;
    for (const Finding& f : findings) {
        std::printf("%-7s %-26s %s\n", f.error ? "ERROR" : "warning", qPrintable(f.scenario), qPrintable(f.what));
        (f.error ? errors : warnings)++;
    }
    std::printf("ux audit: %d errors, %d warnings\n", errors, warnings);
    return errors ? 1 : 0;
}
