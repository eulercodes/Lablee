#pragma once
#include <QMainWindow>
#include <QMap>

#include <QPointer>

#include "Canvas.h"
#include "core/ImageCache.h"
#include "core/ImageLoader.h"
#include "core/Thumbnails.h"
#include "core/Project.h"

class QAction;
class QActionGroup;
class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QListView;

namespace lablee {

class ImageListModel;
class ValidateDialog;


class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    void openPath(const QString& path);  // directory or image file

protected:
    void closeEvent(QCloseEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    QAction* makeAction(const QString& id, const QString& text, const QString& icon, const QString& key);
    void buildActions();
    void buildMenusAndToolbars();
    void buildDocks();
    void refreshIcons();
    void refreshFiles();
    void refreshClasses();
    void refreshAnnotations();
    void refreshTools();
    void refreshTitle();
    void loadIndex(int i);
    bool saveCurrent();
    void chooseDir();
    void chooseOutDir();
    void chooseImage();
    void changeTask(Task t);
    void addClass();
    void renameClass();
    void importClasses();
    void editFormats();
    void exportDataset();
    void setCurrentClass(int c);
    void about();
    void autoLabel();
    void onImageLoaded(const QString& path, int token, const QImage& img, const QString& err);
    void applyLoaded(int index, const QImage& img);
    void prefetchAround(int index);
    void setCacheSize();
    void openValidate();
    void stepImage(int dir);
    void applyFilter(int index);
    void updateImageSummary();
    void moveCurrentClass(int delta);
    void updateClassActions();
    void manageModels();
    void augmentDialog();
    void importCoco();
    void deleteClass();

    Project proj_;
    ImageDoc doc_;
    int cur_ = -1;
    bool dirty_ = false;

    Canvas* canvas_;
    QListView* fileList_;
    QComboBox* filterBox_ = nullptr;
    QLabel *imageSummary_ = nullptr, *countLabel_ = nullptr;
    QListWidget *classList_, *annList_;
    ImageCache cache_;
    ImageLoader* loader_ = nullptr;
    ThumbnailService* thumbs_ = nullptr;
    ImageListModel* fileModel_ = nullptr;
    QPointer<ValidateDialog> validateDlg_;
    int loadToken_ = 0, target_ = -1, pendingSelect_ = -1;
    QComboBox* taskBox_;
    QLabel *posLabel_, *sizeLabel_, *zoomLabel_;
    QActionGroup* toolGroup_;
    QMap<Canvas::Tool, QAction*> toolActions_;
    QMap<QAction*, QString> iconNames_;
    QMap<QString, QAction*> acts_;
    QAction *actUndo_, *actRedo_, *actSave_;
    int curClass_ = 0;
    bool blockSignals_ = false;
};

}  // namespace lablee
