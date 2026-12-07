#pragma once
#include <QAction>
#include <QDialog>
#include <QKeySequence>
#include <QList>
#include <QObject>

class QTableWidget;
class QLineEdit;

namespace lablee {

class HotkeyManager : public QObject {
    Q_OBJECT
public:
    struct Entry {
        QString id, text;
        QAction* action;
        QKeySequence def;
    };
    static HotkeyManager& instance();

    // Registers an action. A saved user override replaces the default.
    void add(const QString& id, QAction* action, const QKeySequence& def);
    const QList<Entry>& entries() const { return entries_; }
    QKeySequence current(const QString& id) const;
    QString conflictWith(const QKeySequence& seq, const QString& exceptId) const;
    void set(const QString& id, const QKeySequence& seq);
    void reset(const QString& id);
    void resetAll();
    bool exportJson(const QString& path) const;
    bool importJson(const QString& path);

signals:
    void changed();

private:
    Entry* find(const QString& id);
    void apply(Entry& e, const QKeySequence& seq);
    QList<Entry> entries_;
};

class HotkeyDialog : public QDialog {
    Q_OBJECT
public:
    explicit HotkeyDialog(QWidget* parent = nullptr);

private:
    void rebuild();
    QTableWidget* table_;
    QLineEdit* filter_;
};

}  // namespace lablee
