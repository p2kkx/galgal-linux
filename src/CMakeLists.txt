add_library(galgalcore STATIC
    core/MediaDates.cpp
    core/Database.cpp
    core/MediaRepository.cpp
    core/MetadataReader.cpp
    core/LibraryScanner.cpp
    core/LibraryWatcher.cpp
    core/ThumbnailCache.cpp
    core/Sections.cpp
    core/FileTimes.cpp
    core/ImageTransform.cpp
    core/TrashService.cpp
    core/Rotation.cpp
    core/TagRepository.cpp
    core/XmpTags.cpp
    core/WriteQueue.cpp
    core/ImageEditor.cpp
    core/EditSaver.cpp
    core/FolderRepository.cpp
    core/NextcloudAccount.cpp
    core/CredentialStore.cpp
    core/LoginFlowV2.cpp
    core/WebDavClient.cpp
    core/OnlineFolderRepository.cpp
    core/CloudThumbnails.cpp
    core/NextcloudClientConfig.cpp
    core/CloudLinker.cpp
    core/CloudOps.cpp
    core/AlbumRepository.cpp
    core/CollectionFile.cpp
    core/CollectionMerge.cpp
    core/CollectionSync.cpp
    core/AlbumUploader.cpp
    core/AlbumExporter.cpp
    core/CloudVideoProxy.cpp
    core/VideoThumbnails.cpp
    core/VideoExporter.cpp
    core/FaceRepository.cpp
    core/AnalysisLog.cpp
    core/AnalysisState.cpp
    core/AnalysisSteps.cpp
    core/FaceClustering.cpp
    core/AnalysisPipeline.cpp
    core/AnalysisLock.cpp
    core/AnalysisExport.cpp
    core/SearchIndex.cpp
    core/ImageMetaEdit.cpp
    core/GpsWriter.cpp
    core/MapClustering.cpp
    core/PerceptualHash.cpp
    core/DuplicateFinder.cpp
    core/BackupRepository.cpp
    core/BackupRunner.cpp
    core/BackupService.cpp
    core/OpenFile.cpp
    core/SingleInstance.cpp
    core/ShuffleQueue.cpp
    core/DesignPalettes.cpp
    core/SettingsCatalog.cpp
    core/PowerState.cpp
    core/ServiceUnits.cpp
    core/ModelLocator.cpp
    core/OpenCvSteps.cpp
    core/TesseractOcr.cpp
)
target_compile_options(galgalcore PRIVATE -fexceptions)
if(OpenCV_FOUND AND TARGET opencv_dnn AND TARGET opencv_objdetect)
    target_compile_definitions(galgalcore PRIVATE GALGAL_HAS_OPENCV)
    target_include_directories(galgalcore PRIVATE ${OpenCV_INCLUDE_DIRS})
    target_link_libraries(galgalcore PRIVATE opencv_core opencv_imgproc opencv_dnn opencv_objdetect)
endif()
if(TESSERACT_FOUND)
    target_compile_definitions(galgalcore PRIVATE GALGAL_HAS_TESSERACT)
    target_link_libraries(galgalcore PRIVATE PkgConfig::TESSERACT)
endif()
target_include_directories(galgalcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(galgalcore PUBLIC Qt6::Core Qt6::Gui Qt6::Sql Qt6::Concurrent PkgConfig::EXIV2 Qt6::Network Qt6Keychain::Qt6Keychain KF6::CoreAddons KF6::I18n KF6::KIOCore)

add_library(galgalapp STATIC
    app/MediaGridModel.cpp
    app/GalleryController.cpp
    app/MediaRangeModel.cpp
    app/GridRowsModel.cpp
    app/ViewerController.cpp
    app/TrashModel.cpp
    app/TagController.cpp
    app/EditorController.cpp
    app/FolderTreeModel.cpp
    app/FolderListModel.cpp
    app/NextcloudController.cpp
    app/AlbumController.cpp
    app/VideoController.cpp
    app/AlbumModel.cpp
    app/AnalysisController.cpp
    app/PersonsModel.cpp
    app/LogModel.cpp
    app/SearchController.cpp
    app/MapController.cpp
    app/DuplicatesController.cpp
    app/BackupController.cpp
    app/ShareController.cpp
    app/OpenFileController.cpp
    app/KidsModeController.cpp
    app/EasterEggController.cpp
    app/DesignController.cpp
)
target_include_directories(galgalapp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/app)
target_link_libraries(galgalapp PUBLIC galgalcore Qt6::Core Qt6::Gui KF6::CoreAddons KF6::I18n)

add_executable(galgal-linux main.cpp)
kconfig_add_kcfg_files(GALGAL_SETTINGS GENERATE_MOC app/Settings.kcfgc)
target_sources(galgal-linux PRIVATE ${GALGAL_SETTINGS} app/ThumbnailImageProvider.cpp app/ViewerImageProvider.cpp app/TrashImageProvider.cpp app/EditorImageProvider.cpp app/HeadlessAnalysis.cpp app/HeadlessBackup.cpp)
target_include_directories(galgal-linux PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/app ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(galgal-linux PRIVATE galgalapp galgalcore Qt6::Quick Qt6::QuickControls2 Qt6::Widgets
    KF6::Kirigami KF6::I18n KF6::ConfigCore KF6::ConfigGui KF6::CoreAddons KF6::KIOCore)

ecm_add_qml_module(galgal-linux URI "org.galgal.linux" VERSION 1.0 GENERATE_PLUGIN_SOURCE)
ecm_target_qml_sources(galgal-linux SOURCES
    qml/Main.qml
    qml/SettingsPage.qml
    qml/SettingsAppearance.qml
    qml/SettingsLibrary.qml
    qml/SettingsNextcloud.qml
    qml/SettingsAnalysis.qml
    qml/SettingsBackup.qml
    qml/NavButton.qml
    qml/SettingsCard.qml
    qml/ThemeApplier.qml
    qml/GalleryPage.qml
    qml/FavoritesPage.qml
    qml/MediaGrid.qml
    qml/MediaTile.qml
    qml/TimeJumpScrollbar.qml
    qml/ViewerPage.qml
    qml/DeleteDialog.qml
    qml/TrashPage.qml
    qml/ZoomableImage.qml
    qml/TagChips.qml
    qml/TagsPage.qml
    qml/VideoPlayer.qml
    qml/VideoEditorPage.qml
    qml/AlbumsPage.qml
    qml/PersonsPage.qml
    qml/LogPage.qml
    qml/MapPage.qml
    qml/DuplicatesPage.qml
    qml/BackupPage.qml
    qml/ShareDialog.qml
    qml/ShuffleViewer.qml
    qml/LuckyWheel.qml
    qml/DayFilm.qml
    qml/ShakePile.qml
    qml/PurposeView.qml
    qml/AddToAlbumDialog.qml
    qml/LocalOnlyDialog.qml
    qml/OnlineFoldersPage.qml
    qml/CloudDeleteDialog.qml
    qml/FoldersPage.qml
    qml/FolderTreePage.qml
    qml/EditorPage.qml
    qml/EditorCanvas.qml
    qml/CropOverlay.qml
    qml/DetailsPanel.qml
    qml/ExpandableSection.qml
)
ecm_finalize_qml_module(galgal-linux)

install(TARGETS galgal-linux ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
