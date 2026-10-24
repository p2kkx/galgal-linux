cmake_minimum_required(VERSION 3.25)
project(galgal-linux VERSION 0.1.0 LANGUAGES CXX)

set(QT_MIN_VERSION 6.8.0)
set(KF_MIN_VERSION 6.13.0)

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMQmlModule)
include(ECMAddTests)
include(FeatureSummary)
include(KDEInstallDirs)
include(KF6I18nMacros OPTIONAL)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui Quick QuickControls2 Sql Concurrent Network Test Widgets)
find_package(Qt6Keychain REQUIRED)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Kirigami I18n Config CoreAddons KIO)
find_package(KF6KirigamiAddons REQUIRED)

find_package(PkgConfig REQUIRED)
pkg_check_modules(EXIV2 REQUIRED IMPORTED_TARGET exiv2)
# Analysis (faces, labels, OCR) is optional: without the libraries the steps report "not available".
find_package(OpenCV QUIET OPTIONAL_COMPONENTS core imgproc dnn objdetect)
pkg_check_modules(TESSERACT IMPORTED_TARGET tesseract)

add_subdirectory(src)
enable_testing()
add_subdirectory(tests)

install(FILES org.galgal.linux.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES org.galgal.linux.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES icons/sc-apps-org.galgal.linux.png DESTINATION ${KDE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME org.galgal.linux.png)

ki18n_install(po)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
