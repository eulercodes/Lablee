#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QStandardPaths>
#include <QTextStream>

#include "core/Project.h"
#include "core/Validator.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#endif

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

// The Windows build is a GUI-subsystem program, which has no console of its own: without this, `lablee --version` and
// `lablee --validate` print nothing when run from a terminal or CI. Attach to the parent's console for CLI use only.
static void attachParentConsole() {
#ifdef Q_OS_WIN
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
#endif
}

static void setupParser(QCommandLineParser& cli) {
    cli.setApplicationDescription("Lablee image annotation tool");
    cli.addHelpOption();
    cli.addVersionOption();
    cli.addOption({"validate", "Check a project folder for annotation problems and exit (add --fix to repair, --json for machine output)", "folder"});
    cli.addOption({"validate-dataset", "Check an exported dataset folder (splits, pairs, leakage) and exit; use --format", "folder"});
    cli.addOption({"install-desktop-entry", "Linux: add Lablee to the application menu and icon theme for this user, then exit"});
    cli.addOption({"remove-desktop-entry", "Linux: remove the entry added by --install-desktop-entry, then exit"});
    cli.addPositionalArgument("path", "Image directory or image file to open");
}

// Headless dataset checks for scripts and CI:
//   lablee --validate DIR [--fix] [--json]            check (and optionally repair) a Lablee project folder
//   lablee --validate-dataset DIR [--format yolo] [--json]   check an exported dataset (images/, labels/, splits)
// Exit status: 0 clean, 1 errors found, 2 usage or I/O problem.
static int cliValidate(int argc, char** argv) {
    QCoreApplication core(argc, argv);
    QTextStream out(stdout), err(stderr);
    QString dir, format = "yolo";
    bool dataset = false, json = false, fix = false;
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == "--validate" && i + 1 < args.size()) dir = args[++i];
        else if (args[i] == "--validate-dataset" && i + 1 < args.size()) { dir = args[++i]; dataset = true; }
        else if (args[i] == "--format" && i + 1 < args.size()) format = args[++i];
        else if (args[i] == "--json") json = true;
        else if (args[i] == "--fix") fix = true;
    }
    if (dir.isEmpty() || !QDir(dir).exists()) { err << "Folder not found: " << dir << "\n"; return 2; }
    lablee::ValidationReport rep;
    if (dataset) {
        rep = lablee::validateDataset(dir, format);
    } else {
        lablee::Project p;
        if (!p.openDir(dir)) { err << "No supported images in " << dir << "\n"; return 2; }
        if (fix) {
            const lablee::FixResult fr = lablee::fixProject(p, {}, lablee::FixOptions());
            if (!fr.error.isEmpty()) { err << "Fix failed: " << fr.error << "\n"; return 2; }
            err << fr.images << " images rewritten: " << fr.clamped << " clamped, " << fr.removedDegenerate << " degenerate removed, "
                << fr.removedDuplicates << " duplicates removed\n";
        }
        rep = lablee::validateProject(p, lablee::ValidateOptions());
    }
    out << (json ? QString::fromUtf8(lablee::reportToJson(rep)) : lablee::reportToText(rep));
    return rep.hasErrors() ? 1 : 0;
}

int main(int argc, char** argv) {
    QCoreApplication::setApplicationName("Lablee");
    QCoreApplication::setOrganizationName("Lablee");
    QCoreApplication::setApplicationVersion(LABLEE_VERSION);

    for (int i = 1; i < argc; ++i) {  // --help and --version must work on machines without a display (CI, SSH)
        const QByteArray a = argv[i];
        if (a == "--help" || a == "-h" || a == "--version" || a == "-v") {
            attachParentConsole();
            QCoreApplication core(argc, argv);
            QCommandLineParser early;
            setupParser(early);
            early.process(core);
            return 0;
        }
    }
    for (int i = 1; i < argc; ++i)
        if (QByteArray(argv[i]) == "--validate" || QByteArray(argv[i]) == "--validate-dataset") { attachParentConsole(); return cliValidate(argc, argv); }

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
    setupParser(cli);
    cli.process(app);

    lablee::MainWindow w;
    w.show();
    if (!cli.positionalArguments().isEmpty()) w.openPath(QDir::current().absoluteFilePath(cli.positionalArguments().first()));
    return app.exec();
}
