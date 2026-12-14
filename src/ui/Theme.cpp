#include "Theme.h"

#include <QApplication>
#include <QByteArray>
#include <QFile>
#include <QGuiApplication>
#include <QPainter>
#include <QPixmap>
#include <QSettings>
#include <QStyleFactory>
#include <QStyleHints>
#include <QSvgRenderer>

namespace lablee {

Theme& Theme::instance() {
    static Theme t;
    return t;
}

// Tokens from application-color-and-styling-guide.md.
// mutedText differs from the guide's #777078 in light mode only: that gray is 4.7:1 on a card but 3.8:1 on the ivory page
// background, where small labels sit, so labels there use #6F6870 (4.5:1).
// primaryText differs from the guide's teal only in dark mode: #39766D reaches 2.85:1 on #252630,
// so active states and focus rings use #4C9E92 (4.7:1) there. Button fills stay #39766D.
static Theme::Colors lightColors() {
    return {"#F1EBDD", "#FFFCF6", "#FFFFFF", "#29252B", "#777078", "#DED6C9",
            "#39766D", "#39766D", "#AD7195", "#55405C", "#C47750", "#9C5835", "#6F6870"};
}
static Theme::Colors darkColors() {
    return {"#191A20", "#252630", "#30313C", "#EEE7DC", "#AAA5B0", "#41404A",
            "#39766D", "#4C9E92", "#AD7195", "#55405C", "#C47750", "#CD8B6A", "#AAA5B0"};
}

void Theme::init() {
    systemPalette_ = QGuiApplication::palette();  // capture before we override it
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    mode_ = Mode(QSettings().value("theme/mode", int(System)).toInt());
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
        if (mode_ == System) apply();
    });
#endif
    apply();
}

void Theme::setMode(Mode m) {
    mode_ = m;
    QSettings().setValue("theme/mode", int(m));
    apply();
}

bool Theme::systemIsDark() const {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const Qt::ColorScheme cs = QGuiApplication::styleHints()->colorScheme();
    if (cs != Qt::ColorScheme::Unknown) return cs == Qt::ColorScheme::Dark;
#endif
    return systemPalette_.color(QPalette::Window).lightness() < 128;
}

void Theme::apply() {
    dark_ = mode_ == Dark || (mode_ == System && systemIsDark());
    colors_ = dark_ ? darkColors() : lightColors();
    const Colors& c = colors_;

    QPalette p;
    p.setColor(QPalette::Window, c.bg);
    p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.surface);
    p.setColor(QPalette::AlternateBase, c.bg);
    p.setColor(QPalette::Text, c.text);
    p.setColor(QPalette::Button, c.surface);
    p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::BrightText, c.text);
    p.setColor(QPalette::ToolTipBase, c.raised);
    p.setColor(QPalette::ToolTipText, c.text);
    p.setColor(QPalette::PlaceholderText, c.muted);
    p.setColor(QPalette::Highlight, c.plum);
    p.setColor(QPalette::HighlightedText, dark_ ? c.text : QColor("#FFFFFF"));
    p.setColor(QPalette::Link, c.primaryText);
    p.setColor(QPalette::Light, c.raised);
    p.setColor(QPalette::Midlight, c.surface);
    p.setColor(QPalette::Mid, c.border);
    p.setColor(QPalette::Dark, c.border);
    p.setColor(QPalette::Shadow, Qt::black);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, c.muted);
    QApplication::setPalette(p);

    // Quiet, flat, moderately rounded; teal for focus and active states, plum for selection, no glow.
    const QString teal = c.primaryText.name();
    const QString tealTint = QColor(c.primaryText.red(), c.primaryText.green(), c.primaryText.blue(), dark_ ? 60 : 45).name(QColor::HexArgb);
    const QString css = QStringLiteral(
        "QToolBar{border:0;spacing:3px;padding:2px;}"
        "QToolButton{border:1px solid transparent;border-radius:6px;padding:3px;}"
        "QToolButton:hover{background:%1;border-color:%3;}"
        "QToolButton:checked{background:%2;border:1px solid %4;}"
        "QDockWidget::title{background:%5;padding:6px;border-bottom:1px solid %3;}"
        "QToolTip{color:%6;background:%1;border:1px solid %3;padding:4px;}"
        "QListWidget,QTableWidget,QTreeWidget{background:%5;border:1px solid %3;border-radius:6px;}"
        "QPushButton{background:%5;border:1px solid %3;border-radius:6px;padding:5px 14px;}"
        "QPushButton:hover{border-color:%4;}"
        "QPushButton:focus,QToolButton:focus{border:2px solid %4;}"
        "QPushButton:focus{padding:4px 13px;}"
        "QCheckBox::indicator,QAbstractItemView::indicator{width:15px;height:15px;border:1px solid %8;border-radius:3px;background:%5;}"
        "QCheckBox::indicator:checked,QAbstractItemView::indicator:checked{background:%7;border-color:%7;image:url(:/icons/ui/check.svg);}"
        "QCheckBox::indicator:hover,QAbstractItemView::indicator:hover{border-color:%4;}"
        "QCheckBox::indicator:focus{border:2px solid %4;}"
        "QCheckBox::indicator:disabled,QAbstractItemView::indicator:disabled{border-color:%3;}"
        "QRadioButton::indicator{width:15px;height:15px;border:1px solid %8;border-radius:8px;background:%5;}"
        "QRadioButton::indicator:checked{background:%7;border-color:%7;image:url(:/icons/ui/radio-dot.svg);}"
        "QRadioButton::indicator:hover{border-color:%4;}"
        "QRadioButton::indicator:focus{border:2px solid %4;}"
        "QLabel[role=\"warning\"]{color:%11;}"
        "QLabel[role=\"muted\"]{color:%12;}"
        "QPushButton:default,QDialogButtonBox QPushButton:default{background:%7;color:#FFFFFF;border:1px solid %7;}"
        "QPushButton:disabled{color:%8;}"
        "QLineEdit,QComboBox,QPlainTextEdit,QTextEdit,QKeySequenceEdit{background:%5;border:1px solid %3;border-radius:6px;padding:3px 6px;}"
        "QLineEdit:focus,QComboBox:focus,QPlainTextEdit:focus,QTextEdit:focus{border:1px solid %4;}"
        "QMenu{background:%1;border:1px solid %3;}QMenu::item:selected{background:%9;color:%10;}"
        "QMenuBar::item:selected{background:%1;}"
        "QProgressBar{border:1px solid %3;border-radius:6px;text-align:center;}QProgressBar::chunk{background:%7;border-radius:5px;}")
        .arg(c.raised.name(), tealTint, c.border.name(), teal, c.surface.name(), c.text.name(),
             c.primary.name(), c.muted.name(), c.plum.name(), dark_ ? c.text.name() : QStringLiteral("#FFFFFF"), c.warning.name(), c.mutedText.name());
    qApp->setStyleSheet(css);
    emit changed();
}

QIcon Theme::icon(const QString& name) const {
    QFile f(":/icons/tools/" + name + ".svg");
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray src = f.readAll();
    auto render = [&](const QColor& col, int size) {
        QByteArray s = src;
        s.replace("currentColor", col.name().toUtf8());
        QSvgRenderer r(s);
        const qreal dpr = 2.0;
        QPixmap pm(int(size * dpr), int(size * dpr));
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        r.render(&p);
        pm.setDevicePixelRatio(dpr);
        return pm;
    };
    QIcon ic;
    QColor dis = colors_.muted;
    dis.setAlpha(120);
    for (int s : {16, 20, 24, 32}) {
        ic.addPixmap(render(colors_.text, s), QIcon::Normal);
        ic.addPixmap(render(dis, s), QIcon::Disabled);
    }
    return ic;
}

QIcon Theme::appIcon() {
    QIcon ic;
    for (int s : {16, 24, 32, 48, 64, 128, 256, 512}) ic.addFile(QString(":/icons/app/lablee-%1.png").arg(s));
    return ic;
}

}  // namespace lablee
