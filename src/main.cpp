#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QStandardPaths>
#include <QTextStream>

#include "ui/MainWindow.h"
#include "ui/Theme.h"

#ifdef Q_OS_LINUX
// Registers (or removes) a desktop entry and icons for the current user, so the launcher, dock and taskbar show
// "Lablee" with its icon even when running from an AppImage without a desktop-integration tool.
static int desktopEntry(bool remove) {
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString desktopFile = data + "/applications/io.lablee.Lablee.desktop";
    const int sizes[] = {16, 24, 32, 48, 64, 128, 256, 512};
    if (remove) {
        QFile::remove(desktopFile);
        for (int s : sizes) QFile::remove(QString("%1/icons/hicolor/%2x%2/apps/io.lablee.Lablee.png").arg(data).arg(s));
        QTextStream(stdout) << "Removed Lablee desktop entry and icons\n";
        return 0;
    }
    QString exec = qEnvironmentVariable("APPIMAGE");
    if (exec.isEmpty()) exec = QCoreApplication::applicationFilePath();
    for (int s : sizes) {
        const QString dir = QString("%1/icons/hicolor/%2x%2/apps").arg(data).arg(s);
        QDir().mkpath(dir);
        QImage(QString(":/icons/app/lablee-%1.png").arg(s)).save(dir + "/io.lablee.Lablee.png");
    }
    QDir().mkpath(data + "/applications");
    QFile f(desktopFile);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream(stderr) << "Cannot write " << desktopFile << "\n";
        return 1;
    }
    QTextStream(&f) << "[Desktop Entry]\nType=Application\nName=Lablee\nGenericName=Image annotation tool\n"
                       "Comment=Label images for detection, segmentation, oriented boxes and 3D cuboids\n"
                       "Exec=\"" << exec << "\" %F\nIcon=io.lablee.Lablee\nTerminal=false\n"
                       "Categories=Graphics;2DGraphics;Qt;\nStartupWMClass=Lablee\n";
    QTextStream(stdout) << "Installed " << desktopFile << "\nLog out and in again if the launcher does not pick it up.\n";
    return 0;
}
#endif

int main(int argc, char** argv) {
    QCoreApplication::setApplicationName("Lablee");
    QCoreApplication::setOrganizationName("Lablee");
    QCoreApplication::setApplicationVersion(LABLEE_VERSION);

#ifdef Q_OS_LINUX
    for (int i = 1; i < argc; ++i) {
        const QByteArray a = argv[i];
        if (a == "--install-desktop-entry" || a == "--remove-desktop-entry") {
            QCoreApplication core(argc, argv);
            return desktopEntry(a == "--remove-desktop-entry");
        }
    }
    // On a Wayland session prefer Wayland but fall back to X11 (XWayland) instead of aborting
    // when the Wayland platform plugin is unavailable.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM") && qEnvironmentVariableIsSet("WAYLAND_DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "wayland;xcb");
#endif

    QApplication::setApplicationDisplayName("Lablee");
    QApplication::setDesktopFileName("io.lablee.Lablee");  // links the window to its .desktop entry and icon on Wayland, GNOME, KDE
    QApplication app(argc, argv);
    app.setWindowIcon(lablee::Theme::appIcon());
    lablee::Theme::instance().init();

    QCommandLineParser cli;
    cli.setApplicationDescription("Lablee image annotation tool");
    cli.addHelpOption();
    cli.addVersionOption();
    cli.addOption({"install-desktop-entry", "Linux: add Lablee to the application menu and icon theme for this user, then exit"});
    cli.addOption({"remove-desktop-entry", "Linux: remove the entry added by --install-desktop-entry, then exit"});
    cli.addPositionalArgument("path", "Image directory or image file to open");
    cli.process(app);

    lablee::MainWindow w;
    w.show();
    if (!cli.positionalArguments().isEmpty()) w.openPath(QDir::current().absoluteFilePath(cli.positionalArguments().first()));
    return app.exec();
}
