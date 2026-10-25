#include <cstdio>
#include <cstdlib>

#include <QApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QStyleHints>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include <KAboutData>
#include <KLocalizedContext>
#include <KLocalizedString>

#include <QDesktopServices>
#include <QDir>
#include <QStandardPaths>
#include <QTimer>

#include "AlbumController.h"
#include "HeadlessAnalysis.h"
#include "HeadlessBackup.h"
#include "BackupController.h"
#include "AlbumModel.h"
#include "AnalysisController.h"
#include "DesignController.h"
#include "DesignPalettes.h"
#include "DuplicatesController.h"
#include "KidsModeController.h"
#include "EasterEggController.h"
#include "LogModel.h"
#include "OpenFile.h"
#include "OpenFileController.h"
#include "SingleInstance.h"
#include "ShareController.h"
#include "MapController.h"
#include "SearchController.h"
#include "PersonsModel.h"
#include "Database.h"
#include "VideoController.h"
#include "EditorController.h"
#include "EditorImageProvider.h"
#include "FolderRepository.h"
#include "FolderListModel.h"
#include "FolderTreeModel.h"
#include "GalleryController.h"
#include "GridRowsModel.h"
#include "NextcloudController.h"
#include "MediaGridModel.h"
#include "OnlineFolderRepository.h"
#include "MediaRangeModel.h"
#include "Settings.h"
#include "TagController.h"
#include "ThumbnailImageProvider.h"
#include "TrashImageProvider.h"
#include "TrashModel.h"
#include "ViewerController.h"
#include "ViewerImageProvider.h"

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (QByteArrayView(argv[i]) == "--analyze" || QByteArrayView(argv[i]) == "--backup") {
            const bool backup = QByteArrayView(argv[i]) == "--backup";
            new QCoreApplication(argc, argv); // never deleted: the thread-local database connection outlives main()
            QCoreApplication::setOrganizationName(QStringLiteral("galgal"));
            QCoreApplication::setApplicationName(QStringLiteral("galgal-linux"));
            KLocalizedString::setApplicationDomain("galgal-linux");
            const QString headlessDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/galgal-linux");
            const int code = backup ? HeadlessBackup::run(headlessDir) : HeadlessAnalysis::run(headlessDir);
            fflush(stdout);
            std::_Exit(code); // skips static destruction, where the thread-local database connections would complain
        }
    }
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("galgal-linux");
    QApplication::setOrganizationName(QStringLiteral("galgal"));
    QApplication::setApplicationName(QStringLiteral("galgal-linux"));
    QApplication::setDesktopFileName(QStringLiteral("org.galgal.linux"));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("org.galgal.linux")));
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    KAboutData about(QStringLiteral("galgal-linux"), i18n("galgal"), QStringLiteral("0.1.0"),
                     i18n("Photo and video gallery"), KAboutLicense::GPL_V3);
    KAboutData::setApplicationData(about);

    const auto applyTheme = [] {
        static constexpr Qt::ColorScheme schemes[] = {Qt::ColorScheme::Unknown, Qt::ColorScheme::Light, Qt::ColorScheme::Dark};
        // a modern look decides light or dark itself; with the System look the chosen colour scheme counts
        const int style = DesignPalettes::clampStyle(Settings::designStyle());
        QGuiApplication::styleHints()->setColorScheme(style == 1 ? Qt::ColorScheme::Light : style == 2 ? Qt::ColorScheme::Dark : schemes[qBound(0, Settings::themeMode(), 2)]);
    };
    applyTheme();
    QObject::connect(Settings::self(), &Settings::themeModeChanged, &app, applyTheme);
    QObject::connect(Settings::self(), &Settings::designStyleChanged, &app, applyTheme);

    // "Open with galgal": files from the command line; a window that is open already takes them over
    const QStringList startupFiles = OpenFile::resolveArguments(app.arguments().mid(1), QDir::currentPath());
    SingleInstance singleInstance(SingleInstance::defaultName());
    if (!singleInstance.listen()) {
        SingleInstance::sendToRunning(SingleInstance::defaultName(), startupFiles);
        return 0;
    }

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/galgal-linux");
    const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/galgal-linux/thumbs");
    if (!Database::open(dataDir + QStringLiteral("/galgal.db"))) {
        return 1;
    }

    OpenFile::clearExternal(); // temporary rows of an earlier session
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [] { OpenFile::clearExternal(); });
    QQmlApplicationEngine engine;
    auto *viewerProvider = new ViewerImageProvider;
    engine.addImageProvider(QStringLiteral("viewer"), viewerProvider);
    engine.addImageProvider(QStringLiteral("editor"), new EditorImageProvider);
    qmlRegisterType<EditorController>("org.galgal.linux", 1, 0, "EditorController");
    auto *thumbProvider = new ThumbnailImageProvider(cacheDir);
    engine.addImageProvider(QStringLiteral("thumb"), thumbProvider);
    qmlRegisterType<MediaGridModel>("org.galgal.linux", 1, 0, "MediaGridModel");
    qmlRegisterType<GridRowsModel>("org.galgal.linux", 1, 0, "GridRowsModel");
    qmlRegisterType<MediaRangeModel>("org.galgal.linux", 1, 0, "MediaRangeModel");
    qmlRegisterType<AlbumModel>("org.galgal.linux", 1, 0, "AlbumModel");
    qmlRegisterType<PersonsModel>("org.galgal.linux", 1, 0, "PersonsModel");
    qmlRegisterType<LogModel>("org.galgal.linux", 1, 0, "LogModel");
    qmlRegisterType<FolderListModel>("org.galgal.linux", 1, 0, "FolderListModel");
    qmlRegisterType<FolderTreeModel>("org.galgal.linux", 1, 0, "FolderTreeModel");
    qmlRegisterType<TrashModel>("org.galgal.linux", 1, 0, "TrashModel");
    qmlRegisterType<ViewerController>("org.galgal.linux", 1, 0, "ViewerController");
    auto *galleryPtr = new GalleryController(&app); // destroyed after the QML engine
    GalleryController &gallery = *galleryPtr;
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "GalleryController", &gallery);
    const auto configureGallery = [&gallery] {
        ScanOptions options;
        options.roots = Settings::libraryFolders();
        options.hideHidden = Settings::hideHiddenFolders();
        options.excludedFolders = Settings::excludedFolders();
        options.writeTagsToFiles = Settings::writeTagsToFiles();
        options.syncFolders = NextcloudClientConfig::forAccount(NextcloudClientConfig::read(), Settings::ncServer(), Settings::ncLoginName());
        gallery.configure(options);
    };
    auto *tagController = new TagController(&app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "TagController", tagController);
    tagController->setWriteToFiles(Settings::writeTagsToFiles());
    QObject::connect(Settings::self(), &Settings::writeTagsToFilesChanged, tagController, [tagController] { tagController->setWriteToFiles(Settings::writeTagsToFiles()); });
    QObject::connect(tagController, &TagController::tagsChanged, &gallery, &GalleryController::notifyChanged);
    QObject::connect(gallery.writeQueue(), &WriteQueue::progress, tagController, &TagController::setQueueState);
    configureGallery();
    tagController->setQueueState(gallery.writeQueue()->pendingCount(), gallery.writeQueue()->parkedCount());
    QObject::connect(Settings::self(), &Settings::libraryFoldersChanged, &gallery, [&] { configureGallery(); gallery.rescan(); });
    QObject::connect(Settings::self(), &Settings::writeTagsToFilesChanged, &gallery, [&] { configureGallery(); });
    QObject::connect(Settings::self(), &Settings::excludedFoldersChanged, &gallery, [&] { configureGallery(); gallery.rescan(); });
    // camera folder: until the user picks one, the folder named DCIM/Camera with the most media
    const auto guessCameraFolder = [] {
        if (Settings::cameraFolder().isEmpty()) {
            const QString guess = FolderRepository().guessCameraFolder();
            if (!guess.isEmpty()) {
                Settings::setCameraFolder(guess);
            }
        }
    };
    guessCameraFolder();
    QObject::connect(&gallery, &GalleryController::libraryChanged, &app, guessCameraFolder);
    QObject::connect(Settings::self(), &Settings::hideHiddenFoldersChanged, &gallery, [&] { configureGallery(); gallery.rescan(); });
    gallery.rescan();

    // Nextcloud: the account is restored from the settings, the password from the keychain
    const QString cloudCache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/galgal-linux/cloud");
    auto *nextcloud = new NextcloudController(CredentialStore::keychain(), cloudCache, dataDir + QStringLiteral("/cloud"), &app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "NextcloudController", nextcloud);
    thumbProvider->setCloud(nextcloud->cloudThumbnails());
    viewerProvider->setCloud(nextcloud->cloudThumbnails());
    nextcloud->setDownloadFolder(Settings::ncDownloadFolder());
    nextcloud->setKeepThumbnails(Settings::ncStoreThumbnails());
    if (!Settings::ncServer().isEmpty() && !Settings::ncLoginName().isEmpty()) {
        nextcloud->setAccount(NextcloudAccount{Settings::ncServer(), Settings::ncLoginName()});
    }
    QObject::connect(nextcloud, &NextcloudController::accountChanged, &app, [](const NextcloudAccount &a) {
        Settings::setNcServer(a.server);
        Settings::setNcLoginName(a.loginName);
        Settings::self()->save();
    });
    QObject::connect(nextcloud, &NextcloudController::accountChanged, &gallery, [&](const NextcloudAccount &) { configureGallery(); gallery.rescan(); });
    QObject::connect(nextcloud, &NextcloudController::loginUrlReady, &app, [](const QUrl &url) { QDesktopServices::openUrl(url); });
    QObject::connect(nextcloud, &NextcloudController::cloudDataChanged, &gallery, &GalleryController::notifyChanged);
    auto *videos = new VideoController(nextcloud, &app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "VideoController", videos);
    QObject::connect(videos, &VideoController::newFileCreated, &gallery, [&gallery] { gallery.rescan(); });
    auto *albums = new AlbumController(nextcloud, &app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "AlbumController", albums);
    albums->setCollectionsFolder(Settings::collectionsFolder());
    albums->setUploadsFolder(Settings::uploadsFolder());
    QObject::connect(Settings::self(), &Settings::collectionsFolderChanged, albums, [albums] { albums->setCollectionsFolder(Settings::collectionsFolder()); });
    QObject::connect(Settings::self(), &Settings::uploadsFolderChanged, albums, [albums] { albums->setUploadsFolder(Settings::uploadsFolder()); });
    QObject::connect(albums, &AlbumController::cloudDataChanged, &gallery, &GalleryController::notifyChanged);
    QTimer::singleShot(3000, albums, &AlbumController::syncNow);
    nextcloud->refreshIfDue();
    auto *cloudTimer = new QTimer(&app);
    cloudTimer->setInterval(OnlineFolderRepository::kRefreshIntervalMs);
    QObject::connect(cloudTimer, &QTimer::timeout, nextcloud, &NextcloudController::refreshIfDue);
    cloudTimer->start();

    auto *analysis = new AnalysisController(dataDir, &app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "AnalysisController", analysis);
    QObject::connect(analysis, &AnalysisController::personsChanged, &gallery, &GalleryController::notifyChanged);

    auto *search = new SearchController(&app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "SearchController", search);
    search->setMinConfidence(Settings::tagMinConfidence());
    QObject::connect(&gallery, &GalleryController::libraryChanged, search, &SearchController::sync);
    QTimer::singleShot(1500, search, &SearchController::sync);

    auto *map = new MapController(&app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "MapController", map);
    QObject::connect(map, &MapController::locationChanged, &gallery, &GalleryController::notifyChanged);

    auto *duplicates = new DuplicatesController(nextcloud->cloudThumbnails(), &app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "DuplicatesController", duplicates);

    auto *backups = new BackupController(dataDir, [nextcloud] { return nextcloud->makeClient(); }, &app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "BackupController", backups);
    QObject::connect(backups, &BackupController::cloudDataChanged, &gallery, &GalleryController::notifyChanged);

    auto *share = new ShareController([nextcloud](const MediaRecord &row) { return nextcloud->cloudThumbnails()->fullFile(row); }, &app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "ShareController", share);

    auto *openFiles = new OpenFileController(startupFiles, &app);
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "OpenFileController", openFiles);
    QObject::connect(&singleInstance, &SingleInstance::filesReceived, openFiles, [openFiles](const QStringList &paths) { openFiles->deliver(OpenFile::resolveArguments(paths, QDir::currentPath())); });

    auto *kids = new KidsModeController(&app);
    kids->setEnabled(Settings::kidsModeEnabled());
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "KidsModeController", kids);

    auto *eggs = new EasterEggController(&app);
    eggs->setEnabled(Settings::easterEggs());
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "EasterEggController", eggs);

    auto *design = new DesignController(&app);
    design->setStyle(Settings::designStyle());
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "DesignController", design);

    engine.addImageProvider(QStringLiteral("trash"), new TrashImageProvider(gallery.trashService()));
    engine.rootContext()->setContextObject(new KLocalizedContext(&engine));
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "Settings", Settings::self());
    engine.loadFromModule("org.galgal.linux", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    return app.exec();
}
