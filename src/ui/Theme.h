#pragma once
#include <QColor>
#include <QIcon>
#include <QObject>
#include <QPalette>

namespace lablee {

class Theme : public QObject {
    Q_OBJECT
public:
    enum Mode { System, Light, Dark };
    struct Colors {
        QColor bg, surface, raised, text, muted, border;
        QColor primary;      // button fill (heritage teal, same in both themes)
        QColor primaryText;  // teal tuned for text, focus rings and active states on this theme's surfaces
        QColor secondary;    // dusty rose
        QColor plum;         // selection
        QColor warm;         // burnt orange (decorative)
        QColor warning;      // burnt orange tuned for text: 4.5:1 on this theme's surfaces
        QColor mutedText;    // secondary text for labels on the window background (the guide's gray needs the card surface)
    };

    static Theme& instance();
    void init();  // call once after QApplication exists
    Mode mode() const { return mode_; }
    void setMode(Mode m);
    bool isDark() const { return dark_; }
    const Colors& colors() const { return colors_; }

    QIcon icon(const QString& toolIconName) const;  // tinted to the current theme
    static QIcon appIcon();

signals:
    void changed();

private:
    Theme() = default;
    void apply();
    bool systemIsDark() const;

    Mode mode_ = System;
    bool dark_ = false;
    Colors colors_;
    QPalette systemPalette_;
};

}  // namespace lablee
