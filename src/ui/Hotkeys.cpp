#include "Hotkeys.h"

#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequenceEdit>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include "UiUtil.h"

namespace lablee {

HotkeyManager& HotkeyManager::instance() {
    static HotkeyManager m;
    return m;
}

HotkeyManager::Entry* HotkeyManager::find(const QString& id) {
    for (Entry& e : entries_) if (e.id == id) return &e;
    return nullptr;
}

void HotkeyManager::apply(Entry& e, const QKeySequence& seq) {
    e.action->setShortcut(seq);
    e.action->setShortcutContext(Qt::WindowShortcut);
    const QString name = e.action->text().remove('&');
    e.action->setToolTip(seq.isEmpty() ? name : QString("%1 (%2)").arg(name, seq.toString(QKeySequence::NativeText)));
}

void HotkeyManager::add(const QString& id, QAction* action, const QKeySequence& def) {
    // A new window registering the same id replaces the old entry; entries never outlive their action.
    entries_.removeIf([&](const Entry& e) { return e.id == id; });
    connect(action, &QObject::destroyed, this, [this, action] { entries_.removeIf([action](const Entry& e) { return e.action == action; }); });
    entries_.append({id, action->text().remove('&'), action, def});
    QSettings s;
    const QString key = "hotkeys/" + id;
    apply(entries_.last(), s.contains(key) ? QKeySequence::fromString(s.value(key).toString()) : def);
}

QKeySequence HotkeyManager::current(const QString& id) const {
    for (const Entry& e : entries_) if (e.id == id) return e.action->shortcut();
    return {};
}

QString HotkeyManager::conflictWith(const QKeySequence& seq, const QString& exceptId) const {
    if (seq.isEmpty()) return {};
    for (const Entry& e : entries_)
        if (e.id != exceptId && e.action->shortcut() == seq) return e.id;
    return {};
}

void HotkeyManager::set(const QString& id, const QKeySequence& seq) {
    Entry* e = find(id);
    if (!e) return;
    apply(*e, seq);
    QSettings().setValue("hotkeys/" + id, seq.toString(QKeySequence::PortableText));
    emit changed();
}

void HotkeyManager::reset(const QString& id) {
    Entry* e = find(id);
    if (!e) return;
    QSettings().remove("hotkeys/" + id);
    apply(*e, e->def);
    emit changed();
}

void HotkeyManager::resetAll() {
    for (Entry& e : entries_) {
        QSettings().remove("hotkeys/" + e.id);
        apply(e, e.def);
    }
    emit changed();
}

bool HotkeyManager::exportJson(const QString& path) const {
    QJsonObject o;
    for (const Entry& e : entries_) o[e.id] = e.action->shortcut().toString(QKeySequence::PortableText);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(o).toJson());
    return true;
}

bool HotkeyManager::importJson(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    for (auto it = o.begin(); it != o.end(); ++it)
        if (find(it.key())) set(it.key(), QKeySequence::fromString(it.value().toString(), QKeySequence::PortableText));
    return true;
}

HotkeyDialog::HotkeyDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Keyboard shortcuts"));
    fitToScreen(this, QSize(560, 640));
    auto* lay = new QVBoxLayout(this);
    filter_ = new QLineEdit;
    filter_->setPlaceholderText(tr("Filter actions"));
    filter_->setClearButtonEnabled(true);
    lay->addWidget(filter_);
    table_ = new QTableWidget(0, 3);
    table_->setHorizontalHeaderLabels({tr("Action"), tr("Shortcut"), QString()});
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table_->verticalHeader()->hide();
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionMode(QAbstractItemView::NoSelection);
    lay->addWidget(table_);

    auto* row = new QHBoxLayout;
    auto* resetAll = new QPushButton(tr("Reset all"));
    auto* imp = new QPushButton(tr("Import..."));
    auto* exp = new QPushButton(tr("Export..."));
    auto* close = new QPushButton(tr("Close"));
    row->addWidget(resetAll); row->addWidget(imp); row->addWidget(exp); row->addStretch(); row->addWidget(close);
    lay->addLayout(row);

    connect(filter_, &QLineEdit::textChanged, this, [this](const QString& t) {
        for (int r = 0; r < table_->rowCount(); ++r)
            table_->setRowHidden(r, !table_->item(r, 0)->text().contains(t, Qt::CaseInsensitive));
    });
    connect(resetAll, &QPushButton::clicked, this, [this] { HotkeyManager::instance().resetAll(); rebuild(); });
    connect(imp, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, tr("Import shortcuts"), {}, "JSON (*.json)");
        if (!p.isEmpty() && HotkeyManager::instance().importJson(p)) rebuild();
    });
    connect(exp, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getSaveFileName(this, tr("Export shortcuts"), "lablee-shortcuts.json", "JSON (*.json)");
        if (!p.isEmpty()) HotkeyManager::instance().exportJson(p);
    });
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    rebuild();
}

void HotkeyDialog::rebuild() {
    HotkeyManager& hm = HotkeyManager::instance();
    table_->setRowCount(0);
    for (const auto& e : hm.entries()) {
        const int r = table_->rowCount();
        table_->insertRow(r);
        table_->setItem(r, 0, new QTableWidgetItem(e.text));
        auto* edit = new QKeySequenceEdit(e.action->shortcut());
        auto* reset = new QPushButton(tr("Reset"));
        table_->setCellWidget(r, 1, edit);
        table_->setCellWidget(r, 2, reset);
        const QString id = e.id;
        connect(edit, &QKeySequenceEdit::editingFinished, this, [this, edit, id] {
            HotkeyManager& m = HotkeyManager::instance();
            QKeySequence seq = edit->keySequence();
            if (seq.count() > 1) seq = QKeySequence(seq[0]);  // single chord only
            const QString other = m.conflictWith(seq, id);
            if (!other.isEmpty()) {
                const auto ans = QMessageBox::question(this, tr("Shortcut in use"),
                    tr("%1 is already assigned to \"%2\". Reassign it?").arg(seq.toString(QKeySequence::NativeText), other));
                if (ans != QMessageBox::Yes) { edit->setKeySequence(m.current(id)); return; }
                m.set(other, QKeySequence());
            }
            m.set(id, seq);
            QTimer::singleShot(0, this, [this] { rebuild(); });
        });
        connect(reset, &QPushButton::clicked, this, [this, id] {
            HotkeyManager::instance().reset(id);
            QTimer::singleShot(0, this, [this] { rebuild(); });
        });
    }
    if (!filter_->text().isEmpty()) emit filter_->textChanged(filter_->text());
}

}  // namespace lablee
