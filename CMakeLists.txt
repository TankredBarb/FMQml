cmake_minimum_required(VERSION 3.21)

# Export compile_commands.json by default so clangd and other C++ language
# servers can discover the exact include paths, defines, and compiler flags.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON CACHE BOOL "Export compile commands for clangd and other tooling" FORCE)

project(FM VERSION 0.1.0 LANGUAGES CXX)

set(FM_GIT_REVISION "Unavailable")
find_package(Git QUIET)
if(Git_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RESULT_VARIABLE FM_GIT_REVISION_RESULT
        OUTPUT_VARIABLE FM_GIT_REVISION_OUTPUT
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(FM_GIT_REVISION_RESULT EQUAL 0 AND NOT FM_GIT_REVISION_OUTPUT STREQUAL "")
        set(FM_GIT_REVISION "${FM_GIT_REVISION_OUTPUT}")
    endif()
endif()

option(BUILD_TESTING "Build and register tests" OFF)
include(CTest)
include(GNUInstallDirs)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake_uninstall.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
    IMMEDIATE @ONLY
)

add_custom_target(uninstall
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(FM_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)
if(FM_WARNINGS_AS_ERRORS)
    if(MSVC)
        add_compile_options(/WX /W4 /wd4702)
    else()
        # Enable warnings as errors, wall, and extra warnings
        add_compile_options(-Werror -Wall -Wextra)
    endif()
endif()


if(WIN32)
    add_compile_definitions(NOMINMAX)
endif()

set(CMAKE_UNITY_BUILD ON)

set(CMAKE_UNITY_BUILD_BATCH_SIZE 8)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Widgets Qml Quick QuickControls2 Concurrent Network NetworkAuth Svg QuickEffects QuickDialogs2)
find_package(Qt6GuiPrivate REQUIRED)
find_package(Qt6QuickPrivate REQUIRED)

qt_standard_project_setup(REQUIRES 6.7)
qt_policy(SET QTP0004 NEW)

if(UNIX AND NOT APPLE)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)
endif()

find_package(Qt6 REQUIRED COMPONENTS Pdf)

option(FM_ENABLE_MEGA_PLUGIN "Enable MEGA.nz provider plugin" ON)
set(HAS_MEGA_PLUGIN OFF)
if(FM_ENABLE_MEGA_PLUGIN)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake/vcpkg-ports/megasdk")
    find_package(SDKlib QUIET)
    if(SDKlib_FOUND)
        message(STATUS "MEGA SDK (SDKlib) found! MEGA plugin is enabled.")
        set(HAS_MEGA_PLUGIN ON)
    else()
        message(STATUS "MEGA SDK (SDKlib) not found! MEGA plugin will not be built.")
    endif()
endif()

option(FM_ENABLE_TELEGRAM_PLUGIN "Enable Telegram shared-files provider plugin" ON)
set(HAS_TELEGRAM_PLUGIN OFF)
set(FM_TELEGRAM_TDLIB_TARGET "")
if(FM_ENABLE_TELEGRAM_PLUGIN)
    find_package(Td QUIET)
    if(Td_FOUND)
        if(TARGET Td::TdStatic)
            set(FM_TELEGRAM_TDLIB_TARGET Td::TdStatic)
        elseif(TARGET Td::TdJson)
            set(FM_TELEGRAM_TDLIB_TARGET Td::TdJson)
        endif()
    endif()

    if(FM_TELEGRAM_TDLIB_TARGET)
        message(STATUS "TDLib found! Telegram provider plugin is enabled.")
        set(HAS_TELEGRAM_PLUGIN ON)
    else()
        message(STATUS "TDLib not found! Telegram provider plugin will not be built.")
    endif()
endif()

option(FM_ENABLE_FFMPEG_THUMBNAILS "Enable FFmpeg video thumbnail extraction" ON)
set(HAS_FFMPEG_THUMBNAILS OFF)
if(FM_ENABLE_FFMPEG_THUMBNAILS)
    if(UNIX AND NOT APPLE)
        pkg_check_modules(FFMPEG_THUMBNAILS QUIET IMPORTED_TARGET
            libavformat
            libavcodec
            libavutil
            libswscale
        )
        if(FFMPEG_THUMBNAILS_FOUND)
            set(HAS_FFMPEG_THUMBNAILS ON)
        else()
            message(WARNING "FFmpeg libraries not found via pkg-config; video thumbnails will be disabled.")
        endif()
    else()
        message(STATUS "FFmpeg video thumbnails are not configured for this platform; feature disabled.")
    endif()
endif()

option(FM_ENABLE_MULTIMEDIA_PREVIEW "Enable experimental QtMultimedia audio playback controls in QuickLook" OFF)
# Uncomment this line to force-enable the experimental audio playback controls.
set(FM_ENABLE_MULTIMEDIA_PREVIEW ON CACHE BOOL "Enable experimental QtMultimedia audio playback controls in QuickLook" FORCE)
set(FM_MULTIMEDIA_PREVIEW_AVAILABLE OFF)
if(FM_ENABLE_MULTIMEDIA_PREVIEW)
    find_package(Qt6 COMPONENTS Multimedia REQUIRED)
    if(Qt6Multimedia_FOUND OR Qt6_Multimedia_FOUND)
        get_target_property(FM_QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)
        execute_process(
            COMMAND "${FM_QMAKE_EXECUTABLE}" -query QT_INSTALL_QML
            OUTPUT_VARIABLE FM_QT_QML_IMPORT_PATH
            OUTPUT_STRIP_TRAILING_WHITESPACE
            COMMAND_ERROR_IS_FATAL ANY
        )
        execute_process(
            COMMAND "${FM_QMAKE_EXECUTABLE}" -query QT_INSTALL_PLUGINS
            OUTPUT_VARIABLE FM_QT_PLUGIN_PATH
            OUTPUT_STRIP_TRAILING_WHITESPACE
            COMMAND_ERROR_IS_FATAL ANY
        )
        set(FM_QT_MULTIMEDIA_QML_DIR "${FM_QT_QML_IMPORT_PATH}/QtMultimedia")
        set(FM_QT_MULTIMEDIA_PLUGIN_DIR "${FM_QT_PLUGIN_PATH}/multimedia")
        file(GLOB FM_QT_MULTIMEDIA_BACKENDS
            "${FM_QT_MULTIMEDIA_PLUGIN_DIR}/*mediaplugin*.dll"
            "${FM_QT_MULTIMEDIA_PLUGIN_DIR}/*mediaplugin*.so"
            "${FM_QT_MULTIMEDIA_PLUGIN_DIR}/*mediaplugin*.dylib"
        )
        if(EXISTS "${FM_QT_MULTIMEDIA_QML_DIR}/qmldir" AND FM_QT_MULTIMEDIA_BACKENDS)
            set(FM_MULTIMEDIA_PREVIEW_AVAILABLE ON)
        elseif(NOT EXISTS "${FM_QT_MULTIMEDIA_QML_DIR}/qmldir")
            message(FATAL_ERROR "Qt6 Multimedia C++ module found, but QML import QtMultimedia was not found at ${FM_QT_MULTIMEDIA_QML_DIR}.")
        else()
            message(FATAL_ERROR "Qt6 Multimedia C++/QML modules found, but no QMediaPlayer backend plugin was found at ${FM_QT_MULTIMEDIA_PLUGIN_DIR}.")
        endif()
    endif()
endif()

qt_add_executable(fm
    src/main.cpp
    src/app/AppServices.cpp
    src/app/AppServices.h
    src/app/MainWindowSetup.cpp
    src/app/MainWindowSetup.h
    src/app/QmlEngineBootstrap.cpp
    src/app/QmlEngineBootstrap.h
    src/app/SplashController.cpp
    src/app/SplashController.h
    src/platform/PlatformIntegration.cpp
    src/platform/PlatformIntegration.h
    src/platform/LinuxFileManager1Protocol.h
    src/platform/openwith/LinuxOpenWithBackend.cpp
    src/platform/openwith/LinuxOpenWithBackend.h
    src/models/DirectoryModel.cpp
    src/models/DirectoryModel.h
    src/models/DirectoryModelFiltering.cpp
    src/models/DirectoryModelInternal.h
    src/models/DirectoryModelLoading.cpp
    src/models/DirectoryModelMutations.cpp
    src/models/DirectoryModelSelection.cpp
    src/models/DirectoryModelWatching.cpp
    src/models/DirectoryModelAlgorithms.cpp
    src/models/DirectoryModelAlgorithms.h
    src/models/DirectoryWatchPolicy.cpp
    src/models/DirectoryWatchPolicy.h
    src/models/DiskUsageModel.cpp
    src/models/DiskUsageModel.h
    src/models/FileSearchModel.cpp
    src/models/FileSearchModel.h
    src/models/FolderCompareModel.cpp
    src/models/FolderCompareModel.h
    src/models/FavoritesModel.cpp
    src/models/FavoritesModel.h
    src/models/TreeModel.cpp
    src/models/TreeModel.h
    src/models/PlacesModel.cpp
    src/models/PlacesModel.h
    src/controllers/FilePanelController.cpp
    src/controllers/FilePanelControllerFilters.cpp
    src/controllers/FilePanelController.h
    src/controllers/FilePanelControllerInternal.h
    src/controllers/FilePanelControllerLaunch.cpp
    src/controllers/FilePanelControllerMutations.cpp
    src/controllers/FilePanelControllerRemoteMutations.cpp
    src/controllers/FilePanelControllerNavigation.cpp
    src/controllers/FilePanelControllerProperties.cpp
    src/controllers/FilePanelControllerSuggestions.cpp
    src/controllers/FileMetadataCoordinator.cpp
    src/controllers/FileMetadataCoordinator.h
    src/controllers/FolderPreviewController.cpp
    src/controllers/FolderPreviewController.h
    src/core/FileEntrySortPolicy.h
    src/controllers/FolderPeekController.cpp
    src/controllers/FolderPeekController.h
    src/controllers/FileSearchController.cpp
    src/controllers/FileSearchController.h
    src/controllers/FolderCompareController.cpp
    src/controllers/FolderCompareController.h
    src/controllers/PluginActionController.cpp
    src/controllers/PluginActionController.h
    src/controllers/DiskUsageController.cpp
    src/controllers/DiskUsageController.h
    src/controllers/DebugInformationController.cpp
    src/controllers/DebugInformationController.h
    src/core/DebugReportSanitizer.cpp
    src/core/DebugReportSanitizer.h
    src/core/DebugReportFormatter.cpp
    src/core/DebugReportFormatter.h
    src/controllers/FavoritesController.cpp
    src/controllers/FavoritesController.h
    src/controllers/AdminController.cpp
    src/controllers/AdminController.h
    src/controllers/AppSettingsController.cpp
    src/controllers/AppSettingsController.h
    src/controllers/SystemTrayController.cpp
    src/controllers/SystemTrayController.h
    src/controllers/WorkspaceController.cpp
    src/controllers/WorkspaceControllerArchives.cpp
    src/controllers/WorkspaceControllerClipboard.cpp
    src/controllers/WorkspaceControllerDelete.cpp
    src/controllers/WorkspaceControllerDrops.cpp
    src/controllers/WorkspaceController.h
    src/controllers/WorkspaceControllerHistory.cpp
    src/controllers/WorkspaceControllerInternal.h
    src/controllers/WorkspaceControllerVolumes.cpp
    src/core/OperationQueue.cpp
    src/core/OperationQueueExecution.cpp
    src/core/OperationQueueCopy.cpp
    src/core/OperationQueueProviderTransfers.cpp
    src/core/OperationQueueAdmin.cpp
    src/core/OperationQueueArchive.cpp
    src/core/OperationQueue.h
    src/core/OperationQueuePlatform.cpp
    src/core/LocalFileCommit.cpp
    src/core/LocalFileCommit.h
    src/core/OperationQueuePrivate.h
    src/core/CleanupSubsystem.cpp
    src/core/CleanupSubsystem.h
    src/core/HistoryManager.cpp
    src/core/HistoryManager.h
    src/core/FileProvider.h
    src/core/FilePanelInteractionPolicy.cpp
    src/core/FilePanelInteractionPolicy.h
    src/core/FileError.cpp
    src/core/FileError.h
    src/core/FileAccessResolver.cpp
    src/core/FileAccessResolver.h
    src/core/LinuxAdminBroker.cpp
    src/core/LinuxAdminBroker.h
    src/core/LinuxAdminPolicy.cpp
    src/core/LinuxAdminPolicy.h
    src/core/LinuxAdminSession.cpp
    src/core/LinuxAdminSession.h
    src/core/FavoritesStore.cpp
    src/core/FavoritesStore.h
    src/core/DirectoryChangeWatcher.cpp
    src/core/DirectoryChangeWatcher.h
    src/core/DiskUsageScanner.cpp
    src/core/DiskUsageScanner.h
    src/core/FileSearchScanner.cpp
    src/core/FileSearchScanner.h
    src/core/FolderCompareScanner.cpp
    src/core/FolderCompareScanner.h
    src/core/QtDirectoryChangeWatcher.cpp
    src/core/QtDirectoryChangeWatcher.h
    src/core/WinDirectoryChangeWatcher.cpp
    src/core/WinDirectoryChangeWatcher.h
    src/core/LocalFileProvider.cpp
    src/core/LocalFileProviderMetadata.inc
    src/core/LocalFileProviderMutations.inc
    src/core/LocalFileProviderScan.inc
    src/core/LocalFileProviderSupport.inc
    src/core/LocalFileProviderTransfers.inc
    src/core/LocalFileProvider.h
    src/core/ArchiveSupport.cpp
    src/core/ArchiveSupport.h
    src/core/ArchiveFileProvider.cpp
    src/core/ArchiveFileProvider.h
    src/core/ArchiveCatalog.cpp
    src/core/ArchiveExtractionService.cpp
    src/core/ArchiveFileProviderInternal.h
    src/core/ArchiveStateCache.cpp
    src/core/ArchiveOperationCallbacks.cpp
    src/core/ArchiveOperationCallbacks.h
    src/core/IsoSupport.cpp
    src/core/IsoSupport.h
    src/core/IsoMountManager.cpp
    src/core/IsoMountManager.h
    src/core/LocalFileBadgeResolver.cpp
    src/core/LocalFileBadgeResolver.h
    src/core/LocalMountPointIndex.cpp
    src/core/LocalMountPointIndex.h
    src/core/FileProviderFactory.cpp
    src/core/FileProviderFactory.h
    src/core/FileActionPolicyEvaluator.cpp
    src/core/FileActionPolicyEvaluator.h
    src/core/FileEntryPresentationResolver.cpp
    src/core/FileEntryPresentationResolver.h
    src/core/PathSemantics.cpp
    src/core/PathSemantics.h
    src/models/DirectoryModelSemanticRoles.cpp
    src/models/DirectoryModelSemanticRoles.h
    src/controllers/FilePanelLoadMorePolicy.cpp
    src/controllers/FilePanelLoadMorePolicy.h
    src/core/FileActionPlugin.h
    src/core/FileProviderPlugin.h
    src/core/PlacesProviderPlugin.h
    src/core/FileProviderPluginRegistry.cpp
    src/core/FileProviderPluginRegistry.h
    src/core/PluginSettingsUi.h
    src/core/PluginSettingsUi.cpp
    src/core/TextPreviewDecorationPlugin.h
    src/core/InstagramAuth.cpp
    src/core/InstagramAuth.h
    src/core/IconProvider.cpp
    src/core/IconProvider.h
    src/core/SvgRecolorProvider.cpp
    src/core/SvgRecolorProvider.h
    src/core/FileTypeIconResolver.cpp
    src/core/FileTypeIconResolver.h
    src/core/LaunchService.cpp
    src/core/LaunchService.h
    src/core/OpenWithService.cpp
    src/core/OpenWithService.h
    src/core/TerminalLauncher.cpp
    src/core/TerminalLauncher.h
    src/core/WallpaperSetter.cpp
    src/core/WallpaperSetter.h
    src/core/ThumbnailProvider.cpp
    src/core/ThumbnailProvider.h
    src/core/ThumbnailDiskCache.cpp
    src/core/ThumbnailDiskCache.h
    src/core/FolderSizeCalculator.cpp
    src/core/FolderSizeCalculator.h
    src/core/FileSpaceUsage.cpp
    src/core/FileSpaceUsage.h
    src/core/ProviderFolderSizeCalculator.cpp
    src/core/ProviderFolderSizeCalculator.h
    src/controllers/ThemeController.cpp
    src/controllers/ThemeController.h
    src/controllers/ThumbnailController.cpp
    src/controllers/ThumbnailController.h
    src/controllers/QuickLookController.cpp
    src/controllers/QuickLookController.h
    src/controllers/QuickLookNavigationController.cpp
    src/controllers/QuickLookNavigationController.h
    src/controllers/BatchRenameSession.cpp
    src/controllers/BatchRenameSession.h
    src/preview/PropertiesImageProvider.cpp
    src/preview/PropertiesImageProvider.h
    src/preview/WallpaperPreviewImageProvider.cpp
    src/preview/WallpaperPreviewImageProvider.h
    src/preview/AudioCoverExtractor.cpp
    src/preview/AudioCoverExtractor.h
    src/preview/ImagePreviewInspector.cpp
    src/preview/ImagePreviewInspector.h
    src/preview/PreviewClassifier.cpp
    src/preview/PreviewClassifier.h
    src/preview/PreviewData.h
    src/core/BookPreviewPlugin.h
    src/preview/PreviewInternal.h
    src/preview/ProviderPreviewMaterializer.cpp
    src/preview/ProviderPreviewMaterializer.h
    src/preview/RemotePreviewCache.cpp
    src/preview/RemotePreviewCache.h
    src/preview/TextPreviewLoader.cpp
    src/preview/TextPreviewLoader.h
    src/preview/text/TextPreviewReader.cpp
    src/preview/text/TextPreviewReader.h
    src/preview/text/TextPreviewTypes.h
    src/preview/text/TextPreviewController.cpp
    src/preview/text/TextPreviewController.h
    src/controllers/PropertiesPreviewController.cpp
    src/controllers/PropertiesPreviewController.h
    src/controllers/PropertiesController.cpp
    src/controllers/PropertiesController.h
    src/controllers/ProviderPropertiesController.cpp
    src/controllers/ProviderPropertiesController.h
    src/controllers/WallpaperPreviewController.cpp
    src/controllers/WallpaperPreviewController.h
    src/core/MetadataExtractor.cpp
    src/core/MetadataExtractor.h
    src/core/WinThumbnailExtractor.cpp
    src/core/WinThumbnailExtractor.h
    src/core/ChecksumCalculator.cpp
    src/core/ChecksumCalculator.h
    src/ui/PanelResizeController.cpp
    src/ui/PanelResizeController.h
    src/ui/framework/FmScrollBarVisual.cpp
    src/ui/framework/FmScrollBarVisual.h
    src/ui/framework/FmDocumentViewVisual.cpp
    src/ui/framework/FmDocumentViewVisual.h
    src/ui/framework/FmProgressBarVisual.cpp
    src/ui/framework/FmProgressBarVisual.h
    src/ui/framework/FmProgressRingVisual.cpp
    src/ui/framework/FmProgressRingVisual.h
    src/ui/framework/FmRubberBandVisual.cpp
    src/ui/framework/FmRubberBandVisual.h
    src/ui/framework/FmSliderVisual.cpp
    src/ui/framework/FmSliderVisual.h
    src/ui/framework/FmSwitchVisual.cpp
    src/ui/framework/FmSwitchVisual.h
    src/ui/framework/FmToggleRowVisual.cpp
    src/ui/framework/FmToggleRowVisual.h
    src/ui/framework/FmCheckBoxVisual.cpp
    src/ui/framework/FmCheckBoxVisual.h
    src/ui/framework/FmComboBoxVisual.cpp
    src/ui/framework/FmComboBoxVisual.h
    src/ui/PropertiesLayout.cpp
    src/ui/PropertiesLayout.h
    src/ui/framework/FmMenuVisual.cpp
    src/ui/framework/FmMenuVisual.h
    src/ui/framework/FmMenuItemVisual.cpp
    src/ui/framework/FmMenuItemVisual.h
    src/ui/framework/FmMenuSeparatorVisual.cpp
    src/ui/framework/FmMenuSeparatorVisual.h
    src/ui/framework/FmSpinBoxVisual.cpp
    src/ui/framework/FmSpinBoxVisual.h
    src/ui/framework/FmButtonVisual.cpp
    src/ui/framework/FmButtonVisual.h
    src/ui/framework/FmIconButtonVisual.cpp
    src/ui/framework/FmIconButtonVisual.h
    src/ui/framework/FmTabBarVisual.cpp
    src/ui/framework/FmTabBarVisual.h
    src/ui/framework/FmTextFieldVisual.cpp
    src/ui/framework/FmTextFieldVisual.h
    src/core/BatchRenameEngine.cpp
    src/core/BatchRenameEngine.h
    src/models/BatchRenameRuleModel.cpp
    src/models/BatchRenameRuleModel.h
    src/models/BatchRenamePreviewModel.cpp
    src/models/BatchRenamePreviewModel.h
    src/core/DriveUtils.cpp
    src/core/DriveUtils.h
    src/core/VolumeMonitor.cpp
    src/core/VolumeMonitor.h
    src/core/SystemInfoProvider.cpp
    src/core/SystemInfoProvider.h
    src/tools/NavigationBenchmark.cpp
    src/tools/NavigationBenchmark.h
    src/tools/FolderMapStress.cpp
    src/tools/FolderMapStress.h
    src/tools/SelectionBenchmark.cpp
    src/tools/SelectionBenchmark.h
    src/ui/DiskUsageTreemapItem.cpp
    src/ui/foldermap/FolderMapItem.cpp
    src/ui/foldermap/FolderMapItem.h
    src/ui/foldermap/MapGpuProbe.cpp
    src/ui/foldermap/MapGpuProbe.h
    src/ui/DiskUsageTreemapItem.h
    src/ui/DiskUsageTreemapLayout.cpp
    src/ui/DiskUsageTreemapLayout.h
    src/ui/DiskUsageSunburstItem.cpp
    src/ui/DiskUsageSunburstItem.h
    src/tools/LocalTransferRegression.cpp
    src/tools/LocalTransferRegression.h
)

target_compile_definitions(fm PRIVATE
    FM_APP_VERSION="${PROJECT_VERSION}"
    FM_BUILD_CONFIGURATION="$<CONFIG>"
    FM_GIT_REVISION="${FM_GIT_REVISION}"
)

set_source_files_properties(
    src/core/OperationQueue.cpp
    src/core/OperationQueueExecution.cpp
    src/core/OperationQueueCopy.cpp
    src/core/OperationQueueProviderTransfers.cpp
    src/core/OperationQueueAdmin.cpp
    src/core/OperationQueueArchive.cpp
    src/core/OperationQueuePlatform.cpp
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON
)

target_precompile_headers(fm PRIVATE
    <QObject>
    <QString>
    <QVariant>
    <QVector>
    <QList>
    <QMap>
    <QSharedPointer>
    <QDebug>
    <memory>
    <vector>
    <string>
    <filesystem>
)

set_source_files_properties(qml/style/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/style/TextColors.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(src/core/WinThumbnailExtractor.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)

if(HAS_FFMPEG_THUMBNAILS)
    target_sources(fm PRIVATE
        src/core/VideoMetadataExtractor.cpp
        src/core/VideoMetadataExtractor.h
        src/core/VideoThumbnailExtractor.cpp
        src/core/VideoThumbnailExtractor.h
    )
    set_source_files_properties(src/core/VideoMetadataExtractor.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
    set_source_files_properties(src/core/VideoThumbnailExtractor.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
endif()

target_include_directories(fm PRIVATE src src/core src/models src/controllers src/ui src/ui/framework src/ui/foldermap)

# Provider plugins are loaded dynamically and link against FileProvider symbols from the host executable.
set_target_properties(fm PROPERTIES ENABLE_EXPORTS TRUE)

if(WIN32)
    set_target_properties(fm PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS TRUE)
endif()

set(MY_QML_FILES
    qml/App.qml
    qml/Splash.qml
    qml/components/ConflictDialog.qml
    qml/components/DeleteConfirmDialog.qml
    qml/components/DiskUsageDialog.qml
    qml/components/ChecksumDialog.qml
    qml/components/BatchRenameDialog.qml
    qml/components/MapRenameDialog.qml
    qml/components/ArchivePasswordDialog.qml
    qml/components/DebugInformationDialog.qml
    qml/components/UiLabOverlay.qml
    qml/components/ui_lab/UiLabOverviewPage.qml
    qml/components/ui_lab/UiLabButtonsPage.qml
    qml/components/ui_lab/UiLabInputsPage.qml
    qml/components/ui_lab/UiLabSelectionPage.qml
    qml/components/ui_lab/UiLabMenusPage.qml
    qml/components/ui_lab/UiLabProgressPage.qml
    qml/components/ui_lab/UiLabScrollbarsPage.qml
    qml/components/ui_lab/UiLabTabsPage.qml
    qml/components/ui_lab/UiLabTypographyPage.qml
    qml/components/ui_lab/UiLabColorsPage.qml
    qml/components/ui_lab/UiLabIconsPage.qml
    qml/components/ui_lab/UiLabListsPage.qml
    qml/components/ui_lab/UiLabDialogsPage.qml
    qml/components/ui_lab/UiLabFolderPreviewPage.qml
    qml/components/ui_lab/UiLabCompositePage.qml
    qml/components/TextColorOverridesOverlay.qml
    qml/components/IconOverridesOverlay.qml
    qml/components/TransparencySettingsOverlay.qml
    qml/components/WallpaperPreviewOverlay.qml
    qml/components/CommandPalette.qml
    qml/components/ColumnPickerMenu.qml
    qml/components/FileBriefAdaptiveDelegate.qml
    qml/components/FileDelegate.qml
    qml/components/FileBriefDelegate.qml
    qml/components/FileBriefResizeDelegate.qml
    qml/components/FileGridResizeDelegate.qml
    qml/components/FilePanel.qml
    qml/components/FavoritesView.qml
    qml/components/favorites/FavoritesRowDelegate.qml
    qml/components/FilePanelHeader.qml
    qml/components/FileTableAdaptiveDelegate.qml
    qml/components/FileTableDelegate.qml
    qml/components/FileTableResizeDelegate.qml
    qml/components/FileWorkspace.qml
    qml/components/HelpDialog.qml
    qml/components/IsoMountDialog.qml
    qml/components/NestedArchiveDialog.qml
    qml/components/KeyBadge.qml
    qml/components/MainToolbar.qml
    qml/components/OperationsDrawer.qml
    qml/components/PathBar.qml
    qml/components/PropertiesDialog.qml
    qml/components/properties/ActionPill.qml
    qml/components/properties/AccessCapabilityRow.qml
    qml/components/properties/DriveInfoRow.qml
    qml/components/properties/DriveMetricCard.qml
    qml/components/properties/PropertiesDetailsPage.qml
    qml/components/properties/PropertiesAccessPage.qml
    qml/components/properties/PropertiesPreviewProbe.qml
    qml/components/properties/PropertiesPreviewPage.qml
    qml/components/properties/PropertiesOverviewSection.qml
    qml/components/properties/PropertiesGeneralPage.qml
    qml/components/properties/PropertiesHashesPage.qml
    qml/components/properties/PropertiesOwnershipPage.qml
    qml/components/properties/PermissionModeRow.qml
    qml/components/properties/UnixIdentityField.qml
    qml/components/settings/SettingsContentBlock.qml
    qml/components/settings/SettingsTabPage.qml
    qml/components/settings/SettingsWorkspaceSection.qml
    qml/components/settings/SettingsFilesSection.qml
    qml/components/settings/SettingsIconOverridesSection.qml
    qml/components/settings/SettingsPerformanceSection.qml
    qml/components/settings/SettingsTransparencySection.qml
    qml/components/settings/SettingsThemesSection.qml
    qml/components/settings/SettingsAppSection.qml
    qml/components/settings/SettingsProvidersSection.qml
    qml/components/settings/SettingsTypographySection.qml
    qml/components/settings/SettingsStateSection.qml
    qml/components/settings/MegaLoginDialog.qml
    qml/components/settings/TelegramLoginDialog.qml
    qml/components/settings/TelegramForgetLocalDataDialog.qml
    qml/components/storage/SystemSummaryCard.qml
    qml/components/storage/StorageDriveGrid.qml
    qml/components/storage/QuickAccessGrid.qml
    qml/components/storage/StorageDriveCard.qml
    qml/components/storage/QuickAccessCard.qml
    qml/components/storage/StorageKeyboardNavigator.qml
    qml/components/properties/SelectedPathRow.qml
    qml/components/properties/SpecialModeToggle.qml
    qml/components/ProviderPropertiesOverlay.qml
    qml/components/FileSearchDialog.qml
    qml/components/FolderCompareDialog.qml
    qml/components/SettingsDialog.qml
    qml/components/SteamProtonLaunchDialog.qml
    qml/components/FontSelectorPopup.qml
    qml/components/DriveContextMenu.qml
    qml/components/DrivePropertiesHero.qml
    qml/components/PreviewPane.qml
    qml/components/QuickLook.qml
    qml/components/QuickLookWindow.qml
    qml/components/ThemeEditorDialog.qml
    qml/components/ThemeEditorPreviewMarkerChip.qml
    qml/components/ThemeEditorPreviewSection.qml
    qml/components/ThemeEditorPreviewCard.qml
    qml/components/ThemeEditorSaveTargetSection.qml
    qml/components/ThemeEditorTokenRow.qml
    qml/components/ThemeSchemeCard.qml
    qml/components/ThemeSelectorMenu.qml
    qml/components/dialogs/DialogFooter.qml
    qml/components/dialogs/DialogHeader.qml
    qml/components/dialogs/DialogListRow.qml
    qml/components/dialogs/DialogSection.qml
    qml/components/dialogs/DialogShell.qml
    qml/components/common/AmbientPanelBackground.qml
    qml/components/common/TranslucentSurface.qml
    qml/components/common/EmptyState.qml
    qml/components/framework/FmScrollBar.qml
    qml/components/framework/FmProgressBar.qml
    qml/components/framework/FmProgressRing.qml
    qml/components/framework/FmSlider.qml
    qml/components/framework/FmSwitch.qml
    qml/components/framework/FmToggleRow.qml
    qml/components/framework/FmCheckBox.qml
    qml/components/framework/FmComboBox.qml
    qml/components/framework/FmMenuBackground.qml
    qml/components/framework/FmMenu.qml
    qml/components/framework/FmMenuItem.qml
    qml/components/framework/FmMenuItemContent.qml
    qml/components/framework/FmMenuToggleItem.qml
    qml/components/framework/FmMenuSeparator.qml
    qml/components/framework/FmSpinBox.qml
    qml/components/framework/FmButton.qml
    qml/components/framework/FmIconButton.qml
    qml/components/framework/FmTabBar.qml
    qml/components/framework/FmTextField.qml
    qml/components/framework/FmTextArea.qml
    qml/components/framework/FmDocumentView.qml
    qml/components/common/IconTile.qml
    qml/components/common/InlineBadge.qml
    qml/components/common/RecolorSvgIcon.qml
    qml/components/common/SurfaceCard.qml
    qml/components/common/PanelHeaderBackground.qml
    qml/components/sidebar/SidebarSectionCard.qml
    qml/components/app/CommandRegistry.qml
    qml/components/app/AppMainMenu.qml
    qml/components/app/AppShortcuts.qml
    qml/components/app/InputCoordinator.qml
    qml/components/app/AdminModeCoordinator.qml
    qml/components/app/WorkspaceOverlays.qml
    qml/components/app/PreviewCoordinator.qml
    qml/components/app/WorkspaceStateCoordinator.qml
    qml/components/toolbar/NavigationControls.qml
    qml/components/toolbar/ToolbarActions.qml
    qml/components/toolbar/ToolbarPathEditor.qml
    qml/components/toolbar/ToolbarSearch.qml
    qml/components/toolbar/ToolbarSegment.qml
    qml/components/toolbar/ViewControls.qml
    qml/components/preview/PreviewHeader.qml
    qml/components/preview/PreviewRenderer.qml
    qml/components/preview/ImagePreview.qml
    qml/components/preview/AudioPreview.qml
    qml/components/preview/ArchivePreview.qml
    qml/components/preview/ArchiveLimitedPreview.qml
    qml/components/preview/BookPreview.qml
    qml/components/preview/ExecutablePreview.qml
    qml/components/preview/FontPreview.qml
    qml/components/preview/FolderPreview.qml
    qml/components/preview/DrivePreview.qml
    qml/components/preview/ProviderPlacePreview.qml
    qml/components/preview/DevicesOverviewPreview.qml
    qml/components/preview/FavoritesOverviewPreview.qml
    qml/components/preview/ZoomableImagePreview.qml
    qml/components/preview/MediaPreview.qml
    qml/components/preview/VideoPreview.qml
    qml/components/preview/UnsupportedPreview.qml
    qml/components/preview/PdfPreviewFallback.qml
    qml/components/preview/PreviewMetaStrip.qml
    qml/components/preview/TextPreview.qml
    qml/components/preview/PreviewFactsPanel.qml
    qml/components/preview/PreviewPropertiesList.qml
    qml/components/filepanel/FilePanelFooter.qml
    qml/components/filepanel/FilePanelGridDelegate.qml
    qml/components/filepanel/FilePanelDetailsPolicy.qml
    qml/components/filepanel/FilePanelErrorBanner.qml
    qml/components/filepanel/FilePanelInlineRenamePolicy.qml
    qml/components/filepanel/FilePanelKeyboardPolicy.qml
    qml/components/filepanel/FilePanelLoadingPolicy.qml
    qml/components/filepanel/FilePanelActionPolicy.qml
    qml/components/filepanel/FilePanelMenuPolicy.qml
    qml/components/filepanel/FilePanelMenuHost.qml
        qml/components/filepanel/FilePanelOverlayHost.qml
        qml/components/filepanel/FolderHoverPreviewCard.qml
        qml/components/filepanel/FolderPreviewIcon.qml
        qml/components/filepanel/FolderPeekOverlay.qml
    qml/components/filepanel/FilePanelCurrentIndexCoordinator.qml
    qml/components/filepanel/FilePanelScrollCoordinator.qml
    qml/components/filepanel/FilePanelWheelHandler.qml
    qml/components/filepanel/FilePanelRenameCoordinator.qml
    qml/components/filepanel/FilePanelHoverCoordinator.qml
    qml/components/filepanel/FilePanelContextMenuCoordinator.qml
    qml/components/filepanel/FilePanelNavigationPolicy.qml
    qml/components/filepanel/FilePanelPathPolicy.qml
    qml/components/filepanel/FilePanelRubberBandPolicy.qml
    qml/components/filepanel/FilePanelSelectionPolicy.qml
    qml/components/filepanel/FilePanelScrollRestorePolicy.qml
    qml/components/filepanel/FilePanelScrollState.qml
    qml/components/filepanel/FilePanelStatusMessagePolicy.qml
    qml/components/filepanel/FilePanelViewAnchorPolicy.qml
    qml/components/filepanel/FilePanelViewRegistry.qml
    qml/components/filepanel/FileViewsReusePolicy.qml
    qml/components/filepanel/FilePanelContextMenu.qml
    qml/components/filepanel/FilePanelEmptyMenu.qml
    qml/components/filepanel/FilePanelDragCoordinator.qml
    qml/components/filepanel/FilePanelDragPreview.qml
    qml/components/filepanel/FilePanelInternalDropOverlay.qml
    qml/components/filepanel/PreviewTransferBridgeOverlay.qml
    qml/components/filepanel/FilePanelDropOverlay.qml
    qml/components/filepanel/OppositePanelDropMenu.qml
    qml/components/filepanel/FilePanelShell.qml
    qml/components/filepanel/FileHoverPreviewCard.qml
    qml/components/filepanel/FileIconCell.qml
    qml/components/filepanel/FileNameEditor.qml
    qml/components/filepanel/FileItemStateLayer.qml
    qml/components/filepanel/SelectionToggleBadge.qml
    qml/components/filepanel/FileAttributeBadges.qml
    qml/components/filepanel/FileMetaText.qml
    qml/components/filepanel/FilePanelSelectionActions.qml
    qml/components/filepanel/FilePanelFilterPopover.qml
    qml/components/filepanel/FilePanelViewMenu.qml
    qml/components/filepanel/FilePanelMapView.qml
    qml/components/filepanel/PluginActionResultDialog.qml
    qml/components/filepanel/PluginUiDialog.qml
    qml/components/PluginManagerDialog.qml
    qml/components/OpenWithDialog.qml
    qml/components/Sidebar.qml
    qml/components/sidebar/SidebarFolderDelegate.qml
    qml/components/sidebar/SidebarPlaceDelegate.qml
    qml/components/sidebar/SidebarRecentDelegate.qml
    qml/components/sidebar/SidebarPlacesSectionHeader.qml
    qml/components/StorageView.qml
    qml/style/Theme.qml
    qml/style/TextColors.qml
)

if (Qt6Pdf_FOUND OR Qt6_Pdf_FOUND)
    list(APPEND MY_QML_FILES qml/components/PdfPreviewer.qml)
endif()

if (FM_MULTIMEDIA_PREVIEW_AVAILABLE)
    list(APPEND MY_QML_FILES
        qml/components/preview/AudioPlaybackControls.qml
        qml/components/preview/VideoPlaybackPreview.qml
    )
endif()

qt_add_qml_module(fm
    URI FM
    VERSION 1.0
    SOURCES
        src/core/OperationQueue.h
        src/controllers/AppSettingsController.h
        src/controllers/FilePanelController.h
        src/controllers/FileSearchController.h
        src/controllers/FolderCompareController.h
        src/controllers/PluginActionController.h
        src/controllers/DiskUsageController.h
        src/controllers/FavoritesController.h
        src/controllers/SystemTrayController.h
        src/models/FavoritesModel.h
        src/controllers/WorkspaceController.h
        src/controllers/ThemeController.h
        src/controllers/QuickLookController.h
        src/controllers/PropertiesPreviewController.h
        src/controllers/PropertiesController.h
        src/controllers/ProviderPropertiesController.h
        src/controllers/WallpaperPreviewController.h
        src/core/ChecksumCalculator.h
        src/ui/PropertiesLayout.h
        src/ui/PanelResizeController.h
        src/ui/framework/FmScrollBarVisual.h
        src/ui/framework/FmDocumentViewVisual.h
        src/ui/framework/FmProgressBarVisual.h
        src/ui/framework/FmProgressRingVisual.h
        src/ui/framework/FmRubberBandVisual.h
        src/ui/framework/FmSliderVisual.h
        src/ui/framework/FmSwitchVisual.h
        src/ui/framework/FmToggleRowVisual.h
        src/ui/framework/FmCheckBoxVisual.h
        src/ui/framework/FmComboBoxVisual.h
        src/ui/framework/FmMenuVisual.h
        src/ui/framework/FmMenuItemVisual.h
        src/ui/framework/FmMenuSeparatorVisual.h
        src/ui/framework/FmSpinBoxVisual.h
        src/ui/framework/FmButtonVisual.h
        src/ui/framework/FmIconButtonVisual.h
        src/ui/framework/FmTabBarVisual.h
        src/ui/framework/FmTextFieldVisual.h
        src/ui/DiskUsageTreemapItem.h
        src/ui/foldermap/FolderMapItem.h
        src/ui/foldermap/MapGpuProbe.h
        src/ui/DiskUsageSunburstItem.h
        src/core/IsoMountManager.h
    QML_FILES
        ${MY_QML_FILES}
    RESOURCES
        qml/assets/checkerboard-dark.svg
        qml/assets/checkerboard-light.svg
        qml/assets/icons/arrow-left.svg
        qml/assets/icons/arrow-right.svg
        qml/assets/icons/chevron-right.svg
        qml/assets/icons/arrow-up.svg
        qml/assets/icons/archive.svg
        qml/assets/icons/badge-archive.svg
        qml/assets/icons/badge-link-broken.svg
        qml/assets/icons/badge-link.svg
        qml/assets/icons/badge-lock.svg
        qml/assets/icons/badge-mount.svg
        qml/assets/icons/badge-pinned.svg
        qml/assets/icons/columns-2.svg
        qml/assets/icons/copy.svg
        qml/assets/icons/clipboard-copy.svg
        qml/assets/icons/delete.svg
        qml/assets/icons/computer.svg
        qml/assets/icons/cut.svg
        qml/assets/icons/desktop.svg
        qml/assets/icons/document.svg
        qml/assets/icons/download.svg
        qml/assets/icons/duplicate.svg
        qml/assets/icons/eject.svg
        qml/assets/icons/exit.svg
        qml/assets/icons/eye.svg
        qml/assets/icons/eye-off.svg
        qml/assets/icons/file-plus.svg
        qml/assets/icons/folder-open.svg
        qml/assets/icons/folder-plus.svg
        qml/assets/icons/folder.svg
        qml/assets/icons/ftp.svg
        qml/assets/icons/file-manager.svg
        qml/assets/icons/app_icon.ico
        qml/assets/icons/app_icon.svg
        qml/assets/icons/app_icon.png
        qml/assets/icons-classic/arrow-left.svg
        qml/assets/icons-classic/arrow-right.svg
        qml/assets/icons-classic/arrow-up.svg
        qml/assets/icons-classic/arrow-down.svg
        qml/assets/icons-classic/operation-drawer-compact.svg
        qml/assets/icons-classic/archive.svg
        qml/assets/icons-classic/album.svg
        qml/assets/icons-classic/artist.svg
        qml/assets/icons-classic/attributes.svg
        qml/assets/icons-classic/badge-archive.svg
        qml/assets/icons-classic/badge-link-broken.svg
        qml/assets/icons-classic/badge-link.svg
        qml/assets/icons-classic/badge-lock.svg
        qml/assets/icons-classic/badge-mount.svg
        qml/assets/icons-classic/badge-pinned.svg
        qml/assets/icons-classic/bitrate.svg
        qml/assets/icons-classic/calendar-clock.svg
        qml/assets/icons-classic/calendar-plus.svg
        qml/assets/icons-classic/checksum.svg
        qml/assets/icons-classic/close.svg
        qml/assets/icons-classic/computer.svg
        qml/assets/icons-classic/columns-2.svg
        qml/assets/icons-classic/copy-to-panel.svg
        qml/assets/icons-classic/copy.svg
        qml/assets/icons-classic/cut.svg
        qml/assets/icons-classic/desktop.svg
        qml/assets/icons-classic/document.svg
        qml/assets/icons-classic/download.svg
        qml/assets/icons-classic/duplicate.svg
        qml/assets/icons-classic/eject.svg
        qml/assets/icons-classic/exit.svg
        qml/assets/icons-classic/file-plus.svg
        qml/assets/icons-classic/folder.svg
        qml/assets/icons-classic/funnel.svg
        qml/assets/icons-classic/folder-compare.svg
        qml/assets/icons-classic/folder-plus.svg
        qml/assets/icons-classic/folder-open.svg
        qml/assets/icons-classic/fullscreen-exit.svg
        qml/assets/icons-classic/fullscreen.svg
        qml/assets/icons-classic/hard-drive.svg
        qml/assets/icons-classic/home.svg
        qml/assets/icons-classic/image.svg
        qml/assets/icons-classic/info.svg
        qml/assets/icons-classic/invert-selection.svg
        qml/assets/icons-classic/view-map.svg
        qml/assets/icons-classic/map-unavailable.svg
        qml/assets/icons-classic/layout-grid.svg
        qml/assets/icons-classic/layout-list.svg
        qml/assets/icons-classic/list.svg
        qml/assets/icons-classic/move-to-panel.svg
        qml/assets/icons-classic/move.svg
        qml/assets/icons-classic/moon.svg
        qml/assets/icons-classic/music.svg
        qml/assets/icons-classic/panel-open.svg
        qml/assets/icons-classic/panel-right.svg
        qml/assets/icons-classic/pause.svg
        qml/assets/icons-classic/paste.svg
        qml/assets/icons-classic/plugin.svg
        qml/assets/icons-classic/play.svg
        qml/assets/icons-classic/refresh.svg
        qml/assets/icons-classic/search.svg
        qml/assets/icons-classic/settings.svg
        qml/assets/icons-classic/select-all.svg
        qml/assets/icons-classic/shield.svg
        qml/assets/icons-classic/star.svg
        qml/assets/icons-classic/star-off.svg
        qml/assets/icons-classic/sun.svg
        qml/assets/icons-classic/tag.svg
        qml/assets/icons-classic/terminal.svg
        qml/assets/icons-classic/text-file.svg
        qml/assets/icons-classic/text-nowrap.svg
        qml/assets/icons-classic/text-wrap.svg
        qml/assets/icons-classic/theme.svg
        qml/assets/icons-classic/video.svg
        qml/assets/icons-classic/volume-2.svg
        qml/assets/icons-classic/volume-x.svg
        qml/assets/icons-classic/eye.svg
        qml/assets/icons-classic/eye-off.svg
        qml/assets/icons-classic/delete.svg
        qml/assets/icons-classic/disk-usage.svg
        qml/assets/icons-classic/duration.svg
        qml/assets/icons-classic/extension.svg
        qml/assets/icons-classic/ftp.svg
        qml/assets/icons-classic/size.svg
        qml/assets/icons-classic/zebra.svg
        qml/assets/icons-classic/sort-ascending.svg
        qml/assets/icons-classic/sort-date-created.svg
        qml/assets/icons-classic/sort-date-modified.svg
        qml/assets/icons-classic/sort-default.svg
        qml/assets/icons-classic/sort-descending.svg
        qml/assets/icons-classic/sort-extension.svg
        qml/assets/icons-classic/sort-folders-first.svg
        qml/assets/icons-classic/sort-mixed.svg
        qml/assets/icons-classic/sort-name.svg
        qml/assets/icons-classic/sort-size.svg
        qml/assets/icons-classic/sort-type.svg
        qml/assets/icons-classic/rename.svg
        qml/assets/icons-classic/reveal.svg
        qml/assets/icons/grid.svg
        qml/assets/icons/hard-drive.svg
        qml/assets/icons/home.svg
        qml/assets/icons/image.svg
        qml/assets/icons/info.svg
        qml/assets/icons/invert-selection.svg
        qml/assets/icons/list.svg
        qml/assets/icons/moon.svg
        qml/assets/icons/move.svg
        qml/assets/icons/plugin.svg
        qml/assets/icons/music.svg
        qml/assets/icons/open.svg
        qml/assets/icons/paste.svg
        qml/assets/icons/refresh.svg
        qml/assets/icons/rename.svg
        qml/assets/icons/reveal.svg
        qml/assets/icons/search.svg
        qml/assets/icons/select-all.svg
        qml/assets/icons/settings.svg
        qml/assets/icons/shield.svg
        qml/assets/icons/star.svg
        qml/assets/icons/star-off.svg
        qml/assets/icons/sun.svg
        qml/assets/icons/tag.svg
        qml/assets/icons/terminal.svg
        qml/assets/icons/text-file.svg
        qml/assets/icons/video.svg
        qml/assets/icons/arrow-down.svg
        qml/assets/icons/artist.svg
        qml/assets/icons/attributes.svg
        qml/assets/icons/album.svg
        qml/assets/icons/bitrate.svg
        qml/assets/icons/calendar-clock.svg
        qml/assets/icons/calendar-plus.svg
        qml/assets/icons/checksum.svg
        qml/assets/icons/disk-usage.svg
        qml/assets/icons/duration.svg
        qml/assets/icons/extension.svg
        qml/assets/icons/size.svg
        qml/assets/icons/sort-ascending.svg
        qml/assets/icons/sort-date-created.svg
        qml/assets/icons/sort-date-modified.svg
        qml/assets/icons/sort-default.svg
        qml/assets/icons/sort-descending.svg
        qml/assets/icons/sort-extension.svg
        qml/assets/icons/sort-folders-first.svg
        qml/assets/icons/sort-name.svg
        qml/assets/icons/sort-size.svg
        qml/assets/icons/sort-type.svg
        qml/assets/icons/sort-mixed.svg
        qml/assets/icons/text-nowrap.svg
        qml/assets/icons/text-wrap.svg
        qml/assets/icons/zebra.svg
        qml/assets/filetypes/archive.svg
        qml/assets/filetypes/code.svg
        qml/assets/filetypes/document.svg
        qml/assets/filetypes/executable.svg
        qml/assets/filetypes/fb2.svg
        qml/assets/filetypes/font.svg
        qml/assets/filetypes/folder.svg
        qml/assets/filetypes/image.svg
        qml/assets/filetypes/music.svg
        qml/assets/filetypes/pdf.svg
        qml/assets/filetypes/presentation.svg
        qml/assets/filetypes/spreadsheet.svg
        qml/assets/filetypes/shortcut.svg
        qml/assets/filetypes/text.svg
        qml/assets/filetypes/video.svg
        qml/assets/filetypes-next/archive.svg
        qml/assets/filetypes-next/code.svg
        qml/assets/filetypes-next/document.svg
        qml/assets/filetypes-next/epub.svg
        qml/assets/filetypes-next/executable.svg
        qml/assets/filetypes-next/fb2.svg
        qml/assets/filetypes-next/folder.svg
        qml/assets/filetypes-next/font.svg
        qml/assets/filetypes-next/gdrive-badge-shared.svg
        qml/assets/filetypes-next/gdrive-badge-shortcut.svg
        qml/assets/filetypes-next/gdrive-badge-trash.svg
        qml/assets/filetypes-next/gdrive-file-shortcut.svg
        qml/assets/filetypes-next/gdrive-load-more.svg
        qml/assets/filetypes-next/gdrive-badge-load-more.svg
        qml/assets/filetypes-next/gdrive.svg
        qml/assets/filetypes-next/instagram.svg
        qml/assets/filetypes-next/instagram-badge-stories.svg
        qml/assets/filetypes-next/instagram-badge-load-more.svg
        qml/assets/filetypes-next/instagram-stories.svg
        qml/assets/filetypes-next/instagram-load-more.svg
        qml/assets/filetypes-next/mega.svg
        qml/assets/filetypes-next/telegram.svg
        qml/assets/filetypes-next/telegram-saved.svg
        qml/assets/filetypes-next/telegram-chats.svg
        qml/assets/filetypes-next/telegram-downloads.svg
        qml/assets/filetypes-next/telegram-badge-chat.svg
        qml/assets/filetypes-next/telegram-badge-channel.svg
        qml/assets/filetypes-next/telegram-badge-downloads.svg
        qml/assets/filetypes-next/telegram-badge-load-more.svg
        qml/assets/filetypes-next/image.svg
        qml/assets/filetypes-next/music.svg
        qml/assets/filetypes-next/pdf.svg
        qml/assets/filetypes-next/presentation.svg
        qml/assets/filetypes-next/shortcut.svg
        qml/assets/filetypes-next/spreadsheet.svg
        qml/assets/filetypes-next/text.svg
        qml/assets/filetypes-next/video.svg
        qml/assets/toolbar-next/arrow-left.svg
        qml/assets/toolbar-next/arrow-right.svg
        qml/assets/toolbar-next/arrow-up.svg
        qml/assets/toolbar-next/columns-2.svg
        qml/assets/toolbar-next/copy.svg
        qml/assets/toolbar-next/copy-to-panel.svg
        qml/assets/toolbar-next/eye.svg
        qml/assets/toolbar-next/eye-off.svg
        qml/assets/toolbar-next/folder-plus.svg
        qml/assets/toolbar-next/folder-compare.svg
        qml/assets/toolbar-next/funnel.svg
        qml/assets/toolbar-next/info.svg
        qml/assets/toolbar-next/layout-grid.svg
        qml/assets/toolbar-next/layout-list.svg
        qml/assets/toolbar-next/list.svg
        qml/assets/toolbar-next/moon.svg
        qml/assets/toolbar-next/move.svg
        qml/assets/toolbar-next/move-to-panel.svg
        qml/assets/toolbar-next/pause.svg
        qml/assets/toolbar-next/panel-open.svg
        qml/assets/toolbar-next/panel-right.svg
        qml/assets/toolbar-next/play.svg
        qml/assets/toolbar-next/refresh-cw.svg
        qml/assets/toolbar-next/search.svg
        qml/assets/toolbar-next/sun.svg
        qml/assets/toolbar-next/volume-2.svg
        qml/assets/toolbar-next/volume-x.svg
)

target_link_libraries(fm
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::GuiPrivate Qt6::QuickPrivate
        Qt6::Widgets
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::QuickEffects
        Qt6::QuickDialogs2
        Qt6::Concurrent
        Qt6::Network
        Qt6::Svg
)

find_package(unofficial-bit7z CONFIG QUIET)
if(NOT unofficial-bit7z_FOUND)
    find_package(bit7z CONFIG QUIET)
endif()

set(FM_BIT7Z_TARGET "")
foreach(candidate unofficial::bit7z::bit7z64 bit7z::bit7z bit7z64 bit7z)
    if(TARGET ${candidate})
        set(FM_BIT7Z_TARGET ${candidate})
        break()
    endif()
endforeach()

if(FM_BIT7Z_TARGET STREQUAL "")
    message(FATAL_ERROR "bit7z is required for archive support. Install unofficial-bit7z/bit7z and add its prefix to CMAKE_PREFIX_PATH or set unofficial-bit7z_DIR/bit7z_DIR.")
endif()

message(STATUS "bit7z found via target ${FM_BIT7Z_TARGET}; archive support is required.")
target_link_libraries(fm PRIVATE ${FM_BIT7Z_TARGET})
target_compile_definitions(fm PRIVATE HAS_UNOFFICIAL_BIT7Z)

if (Qt6Pdf_FOUND OR Qt6_Pdf_FOUND)
    message(STATUS "Qt6 PDF module found and enabled!")
    target_link_libraries(fm PRIVATE Qt6::Pdf)
    target_compile_definitions(fm PRIVATE HAS_QT_PDF)
else()
    message(WARNING "Qt6 PDF module NOT found! PDF previews will fall back to Windows Shell icons.")
endif()

if(HAS_FFMPEG_THUMBNAILS)
    message(STATUS "FFmpeg video thumbnails are enabled.")
    target_link_libraries(fm PRIVATE PkgConfig::FFMPEG_THUMBNAILS)
    target_compile_definitions(fm PRIVATE HAS_FFMPEG_THUMBNAILS)
endif()

if(UNIX AND NOT APPLE)
    target_link_libraries(fm PRIVATE PkgConfig::LIBSECRET)
    target_compile_definitions(fm PRIVATE HAS_LIBSECRET)
endif()
if(WIN32)
    target_link_libraries(fm PRIVATE Advapi32)
endif()

set(FM_TAGLIB_AVAILABLE OFF)
set(FM_TAGLIB_TARGET "")
set(FM_TAGLIB_LIBRARIES "")
set(FM_TAGLIB_INCLUDE_DIRS "")

find_package(TagLib CONFIG QUIET)
if (TagLib_FOUND)
    message(STATUS "TagLib found via CONFIG!")
    set(FM_TAGLIB_AVAILABLE ON)
    set(FM_TAGLIB_TARGET TagLib::TagLib)
else()
    find_package(TagLib QUIET)
    if (TagLib_FOUND)
        message(STATUS "TagLib found via MODULE!")
        set(FM_TAGLIB_AVAILABLE ON)
        set(FM_TAGLIB_LIBRARIES ${TagLib_LIBRARIES})
        set(FM_TAGLIB_INCLUDE_DIRS ${TagLib_INCLUDES} ${TagLib_INCLUDE_DIRS})
    else()
        message(WARNING "TagLib NOT found! Audio metadata extraction will be disabled.")
    endif()
endif()

if(FM_TAGLIB_AVAILABLE)
    if(FM_TAGLIB_TARGET)
        target_link_libraries(fm PRIVATE ${FM_TAGLIB_TARGET})
    else()
        target_link_libraries(fm PRIVATE ${FM_TAGLIB_LIBRARIES})
        target_include_directories(fm PRIVATE ${FM_TAGLIB_INCLUDE_DIRS})
    endif()
    target_compile_definitions(fm PRIVATE HAS_TAGLIB)
endif()


if(WIN32)
    set_target_properties(fm PROPERTIES WIN32_EXECUTABLE TRUE)
    target_sources(fm PRIVATE
        fm.rc
        src/platform/WindowsTaskbarProgress.cpp
        src/platform/WindowsTaskbarProgress.h
    )
    set_source_files_properties(fm.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/qml/assets/icons/app_icon.ico"
    )
    target_link_libraries(fm PRIVATE Shell32 Comctl32 VirtDisk Ole32 Uuid Advapi32 Authz Dwmapi Cfgmgr32 Setupapi)

    # Resolve vcpkg installed dir and dependency DLLs (TagLib, ZLib) on Windows.
    set(FM_VCPKG_ROOT "")
    if(DEFINED VCPKG_ROOT)
        set(FM_VCPKG_ROOT "${VCPKG_ROOT}")
    elseif(DEFINED ENV{VCPKG_ROOT})
        file(TO_CMAKE_PATH "$ENV{VCPKG_ROOT}" FM_VCPKG_ROOT)
    elseif(CMAKE_TOOLCHAIN_FILE MATCHES "[/\\\\]scripts[/\\\\]buildsystems[/\\\\]vcpkg\\.cmake$")
        get_filename_component(FM_VCPKG_BUILDSYSTEM_DIR "${CMAKE_TOOLCHAIN_FILE}" DIRECTORY)
        get_filename_component(FM_VCPKG_ROOT "${FM_VCPKG_BUILDSYSTEM_DIR}/../.." ABSOLUTE)
    endif()
    set(FM_VCPKG_TRIPLET "${VCPKG_TARGET_TRIPLET}")
    if(FM_VCPKG_TRIPLET STREQUAL "")
        set(FM_VCPKG_TRIPLET "x64-windows")
    endif()
    set(FM_VCPKG_INSTALLED_DIR "${FM_VCPKG_ROOT}/installed/${FM_VCPKG_TRIPLET}")

    set(FM_VCPKG_ZLIB_RELEASE_PATH "")
    set(FM_VCPKG_ZLIB_DEBUG_PATH "")
    if(FM_VCPKG_ROOT AND EXISTS "${FM_VCPKG_INSTALLED_DIR}")
        foreach(FM_ZLIB_CANDIDATE libz.dll z.dll zlib1.dll)
            if(NOT FM_VCPKG_ZLIB_RELEASE_PATH AND EXISTS "${FM_VCPKG_INSTALLED_DIR}/bin/${FM_ZLIB_CANDIDATE}")
                set(FM_VCPKG_ZLIB_RELEASE_PATH "${FM_VCPKG_INSTALLED_DIR}/bin/${FM_ZLIB_CANDIDATE}")
            endif()
        endforeach()
        foreach(FM_ZLIB_CANDIDATE libzd.dll zd.dll zlibd1.dll libz.dll z.dll zlib1.dll)
            if(NOT FM_VCPKG_ZLIB_DEBUG_PATH AND EXISTS "${FM_VCPKG_INSTALLED_DIR}/debug/bin/${FM_ZLIB_CANDIDATE}")
                set(FM_VCPKG_ZLIB_DEBUG_PATH "${FM_VCPKG_INSTALLED_DIR}/debug/bin/${FM_ZLIB_CANDIDATE}")
            endif()
        endforeach()
        if(NOT FM_VCPKG_ZLIB_RELEASE_PATH AND FM_VCPKG_ZLIB_DEBUG_PATH)
            set(FM_VCPKG_ZLIB_RELEASE_PATH "${FM_VCPKG_ZLIB_DEBUG_PATH}")
        elseif(NOT FM_VCPKG_ZLIB_DEBUG_PATH AND FM_VCPKG_ZLIB_RELEASE_PATH)
            set(FM_VCPKG_ZLIB_DEBUG_PATH "${FM_VCPKG_ZLIB_RELEASE_PATH}")
        endif()
    endif()

    if(FM_TAGLIB_AVAILABLE AND FM_VCPKG_ROOT AND EXISTS "${FM_VCPKG_INSTALLED_DIR}" AND NOT (VCPKG_TOOLCHAIN AND VCPKG_APPLOCAL_DEPS))
        set(FM_VCPKG_TAG_RELEASE_PATH "")
        set(FM_VCPKG_TAG_DEBUG_PATH "")
        if(EXISTS "${FM_VCPKG_INSTALLED_DIR}/bin/tag.dll")
            set(FM_VCPKG_TAG_RELEASE_PATH "${FM_VCPKG_INSTALLED_DIR}/bin/tag.dll")
        endif()
        foreach(FM_TAG_CANDIDATE tag.dll tagd.dll)
            if(NOT FM_VCPKG_TAG_DEBUG_PATH AND EXISTS "${FM_VCPKG_INSTALLED_DIR}/debug/bin/${FM_TAG_CANDIDATE}")
                set(FM_VCPKG_TAG_DEBUG_PATH "${FM_VCPKG_INSTALLED_DIR}/debug/bin/${FM_TAG_CANDIDATE}")
            endif()
        endforeach()
        if(NOT FM_VCPKG_TAG_RELEASE_PATH AND FM_VCPKG_TAG_DEBUG_PATH)
            set(FM_VCPKG_TAG_RELEASE_PATH "${FM_VCPKG_TAG_DEBUG_PATH}")
        elseif(NOT FM_VCPKG_TAG_DEBUG_PATH AND FM_VCPKG_TAG_RELEASE_PATH)
            set(FM_VCPKG_TAG_DEBUG_PATH "${FM_VCPKG_TAG_RELEASE_PATH}")
        endif()

        set(FM_VCPKG_FM_DLLS "")
        if(FM_VCPKG_ZLIB_RELEASE_PATH OR FM_VCPKG_ZLIB_DEBUG_PATH)
            list(APPEND FM_VCPKG_FM_DLLS "$<IF:$<CONFIG:Debug>,${FM_VCPKG_ZLIB_DEBUG_PATH},${FM_VCPKG_ZLIB_RELEASE_PATH}>")
        endif()
        if(FM_VCPKG_TAG_RELEASE_PATH OR FM_VCPKG_TAG_DEBUG_PATH)
            list(APPEND FM_VCPKG_FM_DLLS "$<IF:$<CONFIG:Debug>,${FM_VCPKG_TAG_DEBUG_PATH},${FM_VCPKG_TAG_RELEASE_PATH}>")
        endif()
        if(FM_VCPKG_FM_DLLS)
            add_custom_command(TARGET fm POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${FM_VCPKG_FM_DLLS}
                    $<TARGET_FILE_DIR:fm>
                COMMENT "Copying TagLib and ZLib DLLs from vcpkg to output folder..."
            )
        endif()
    endif()

    add_executable(access_audit EXCLUDE_FROM_ALL
        tools/access-audit/main.cpp
        src/core/FileAccessResolver.cpp
        src/core/FileAccessResolver.h
    )
    target_compile_definitions(access_audit PRIVATE FM_ACCESS_RESOLVER_LOCAL_ONLY NOMINMAX WIN32_LEAN_AND_MEAN)
    target_include_directories(access_audit PRIVATE src src/core)
    target_link_libraries(access_audit PRIVATE Qt6::Core Advapi32 Authz)
endif()


if(UNIX AND NOT APPLE)
    target_sources(fm PRIVATE
        src/core/LinuxFileEnumerator.cpp
        src/core/LinuxFileEnumerator.h
        src/core/ArchiveSupport.cpp
        src/core/ArchiveSupport.h
        src/core/DriveUtils.cpp
        src/core/DriveUtils.h
        src/core/LocalFileBadgeResolver.cpp
        src/core/LocalFileBadgeResolver.h
        src/core/LocalMountPointIndex.cpp
        src/core/LocalMountPointIndex.h
        src/core/LinuxDeviceMonitor.cpp
        src/core/LinuxDeviceMonitor.h
        src/core/LinuxDirectoryChangeWatcher.cpp
        src/core/LinuxDirectoryChangeWatcher.h
        src/core/LinuxTransferPolicy.cpp
        src/core/LinuxTransferPolicy.h
        src/platform/LinuxFileManager1.cpp
        src/platform/LinuxFileManager1.h
        src/platform/LinuxServiceMenuBackend.cpp
        src/platform/LinuxServiceMenuBackend.h
        src/platform/LinuxSleepInhibitor.cpp
        src/platform/LinuxSleepInhibitor.h
        src/platform/LinuxTaskbarProgress.cpp
        src/platform/LinuxTaskbarProgress.h
        src/platform/LinuxTaskbarProgressProtocol.h
    )
    target_link_libraries(fm PRIVATE Qt6::DBus)

    add_executable(fm-admin-helper
        src/admin/fm-admin-helper.cpp
        src/core/LinuxAdminBroker.cpp
        src/core/LinuxAdminBroker.h
        src/core/LinuxAdminPolicy.cpp
        src/core/LinuxAdminPolicy.h
    )
    target_include_directories(fm-admin-helper PRIVATE src/core)
    target_link_libraries(fm-admin-helper PRIVATE Qt6::Core)

    add_executable(fm-space-helper src/admin/fm-space-helper.cpp src/core/BtrfsSpaceProtocol.h)
    target_include_directories(fm-space-helper PRIVATE src/core)
    target_link_libraries(fm-space-helper PRIVATE Qt6::Core Qt6::DBus)
    set(FM_DBUS_SYSTEM_CONFIG_DIR "/etc/dbus-1/system.d" CACHE PATH "System D-Bus policy directory")
    configure_file(packaging/linux/io.fmqml.fm.Space.service.in
        "${CMAKE_CURRENT_BINARY_DIR}/io.fmqml.fm.Space.service" @ONLY)
    install(TARGETS fm-space-helper RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/fm" COMPONENT SpaceHelper)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/io.fmqml.fm.Space.service"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/dbus-1/system-services" COMPONENT SpaceHelper)
    install(FILES packaging/linux/io.fmqml.fm.Space.conf
        DESTINATION "${FM_DBUS_SYSTEM_CONFIG_DIR}" COMPONENT SpaceHelper)

    set(FM_ADMIN_HELPER_INSTALL_DIR "${CMAKE_INSTALL_LIBEXECDIR}/fm")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/io.fmqml.fm.admin.policy.in"
        "${CMAKE_CURRENT_BINARY_DIR}/io.fmqml.fm.admin.policy"
        @ONLY
    )

    install(TARGETS fm
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )
    install(TARGETS fm-admin-helper
        RUNTIME DESTINATION "${FM_ADMIN_HELPER_INSTALL_DIR}"
    )
    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/io.fmqml.fm.admin.policy"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/polkit-1/actions"
    )
    install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/fm.desktop"
        DESTINATION share/applications
    )
    install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/qml/assets/icons/app_icon.png"
        DESTINATION share/icons/hicolor/256x256/apps
        RENAME fm.png
    )
endif()

if (FM_MULTIMEDIA_PREVIEW_AVAILABLE)
    message(STATUS "Qt6 Multimedia and QML import found; experimental audio playback controls are enabled!")
    target_link_libraries(fm PRIVATE Qt6::Multimedia)
    target_compile_definitions(fm PRIVATE
        HAS_QT_MULTIMEDIA
        FM_QT_QML_IMPORT_PATH="${FM_QT_QML_IMPORT_PATH}"
        FM_QT_PLUGIN_PATH="${FM_QT_PLUGIN_PATH}"
    )
else()
    message(STATUS "Experimental audio playback controls are disabled.")
endif()

set(FM_PROVIDER_PLUGIN_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/plugins/providers")
set(FM_PROVIDER_PLUGIN_IMPORT_DIR "${CMAKE_CURRENT_BINARY_DIR}/plugins/provider-imports")
set(FM_PROVIDER_PLUGIN_INSTALL_DIR "${CMAKE_INSTALL_BINDIR}/plugins/providers")

install(DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}/"
    DESTINATION "${FM_PROVIDER_PLUGIN_INSTALL_DIR}"
    FILES_MATCHING
        PATTERN "*.so"
        PATTERN "*.dll"
        PATTERN "*.dylib"
)

qt_add_plugin(fm_book_preview_plugin
    CLASS_NAME BuiltinBookPreviewPlugin
    src/plugins/books/BookPreviewPlugin.cpp
    src/plugins/books/BookPreviewPlugin.h
    src/plugins/books/BookPagination.cpp
    src/plugins/books/BookPagination.h
    src/plugins/books/EpubPreviewLoader.cpp
    src/plugins/books/EpubPreviewLoader.h
    src/plugins/books/Fb2PreviewLoader.cpp
    src/plugins/books/Fb2PreviewLoader.h
)
target_include_directories(fm_book_preview_plugin PRIVATE src src/core src/preview src/plugins/books)
target_link_libraries(fm_book_preview_plugin PRIVATE Qt6::Core Qt6::Gui fm)
target_compile_definitions(fm_book_preview_plugin PRIVATE HAS_UNOFFICIAL_BIT7Z)
set_target_properties(fm_book_preview_plugin PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
)
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(fm_book_preview_plugin PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )
endforeach()

set_source_files_properties(src/plugins/code_highlighting/CodeHighlightingSettings.qml
    PROPERTIES QT_RESOURCE_ALIAS CodeHighlightingSettings.qml
)

qt_add_plugin(fm_code_highlighting_plugin
    CLASS_NAME CodeHighlightingPlugin
    src/plugins/code_highlighting/CodeHighlightingPlugin.cpp
    src/plugins/code_highlighting/CodeHighlightingPlugin.h
    src/plugins/code_highlighting/CodeHighlighter.cpp
    src/plugins/code_highlighting/CodeHighlighter.h
)
qt_add_resources(fm_code_highlighting_plugin code_highlighting_qml
    PREFIX "/code_highlighting"
    FILES src/plugins/code_highlighting/CodeHighlightingSettings.qml
)
target_include_directories(fm_code_highlighting_plugin PRIVATE src src/core src/plugins/code_highlighting)
target_link_libraries(fm_code_highlighting_plugin PRIVATE Qt6::Core Qt6::Gui Qt6::Qml fm)
set_target_properties(fm_code_highlighting_plugin PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
)
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(fm_code_highlighting_plugin PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )
endforeach()

qt_add_plugin(fm_mock_provider
    CLASS_NAME MockFileProviderPlugin
    src/plugins/mock/MockFileProviderPlugin.cpp
    src/plugins/mock/MockFileProviderPlugin.h
)

target_include_directories(fm_mock_provider PRIVATE src src/core)
target_link_libraries(fm_mock_provider PRIVATE Qt6::Core fm)
set_target_properties(fm_mock_provider PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
)

foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(fm_mock_provider PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )
endforeach()

if(FM_TAGLIB_AVAILABLE)
    set_source_files_properties(src/plugins/audio_tags/AudioTagEditor.qml
        PROPERTIES QT_RESOURCE_ALIAS AudioTagEditor.qml
    )

    qt_add_plugin(fm_audio_tag_editor_plugin
        CLASS_NAME AudioTagEditorPlugin
        src/plugins/audio_tags/AudioTagEditorBackend.cpp
        src/plugins/audio_tags/AudioTagEditorBackend.h
        src/plugins/audio_tags/AudioTagEditModel.cpp
        src/plugins/audio_tags/AudioTagEditModel.h
        src/plugins/audio_tags/AudioTagEditorSession.cpp
        src/plugins/audio_tags/AudioTagEditorSession.h
        src/plugins/audio_tags/AudioTagEditorPlugin.cpp
        src/plugins/audio_tags/AudioTagEditorPlugin.h
    )

    qt_add_resources(fm_audio_tag_editor_plugin audio_tag_editor_qml
        PREFIX "/audio_tags"
        FILES
            src/plugins/audio_tags/AudioTagEditor.qml
    )

    target_include_directories(fm_audio_tag_editor_plugin PRIVATE src src/core ${FM_TAGLIB_INCLUDE_DIRS})
    target_link_libraries(fm_audio_tag_editor_plugin PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Concurrent fm)
    if(FM_TAGLIB_TARGET)
        target_link_libraries(fm_audio_tag_editor_plugin PRIVATE ${FM_TAGLIB_TARGET})
    else()
        target_link_libraries(fm_audio_tag_editor_plugin PRIVATE ${FM_TAGLIB_LIBRARIES})
    endif()
    target_compile_definitions(fm_audio_tag_editor_plugin PRIVATE HAS_TAGLIB)
    set_target_properties(fm_audio_tag_editor_plugin PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )

    foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(fm_audio_tag_editor_plugin PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
        )
    endforeach()
endif()

qt_add_plugin(fm_ftp_provider
    CLASS_NAME FtpFileProviderPlugin
    src/plugins/ftp/FtpFileProviderPlugin.cpp
    src/plugins/ftp/FtpFileProviderPlugin.h
)

target_include_directories(fm_ftp_provider PRIVATE src src/core)
target_link_libraries(fm_ftp_provider PRIVATE Qt6::Core Qt6::Concurrent Qt6::Network fm)
set_target_properties(fm_ftp_provider PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
)

foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(fm_ftp_provider PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )
endforeach()

if(UNIX AND NOT APPLE)
    find_package(libssh 0.12 CONFIG QUIET)
    if(TARGET ssh)
        qt_add_plugin(fm_sftp_provider
            CLASS_NAME SftpFileProviderPlugin
            src/plugins/sftp/SftpFileProviderPlugin.cpp
            src/plugins/sftp/SftpFileProviderPlugin.h
            src/plugins/sftp/SftpPath.cpp
            src/plugins/sftp/SftpPath.h
            src/plugins/sftp/SftpClient.cpp
            src/plugins/sftp/SftpClient.h
            src/plugins/sftp/SftpConnectionController.cpp
            src/plugins/sftp/SftpConnectionController.h
            src/plugins/sftp/SftpProfiles.cpp
            src/plugins/sftp/SftpProfiles.h
            src/plugins/sftp/SftpFileProvider.cpp
            src/plugins/sftp/SftpFileProvider.h
        )
        set_source_files_properties(src/plugins/sftp/SftpSettingsCard.qml
            PROPERTIES QT_RESOURCE_ALIAS SftpSettingsCard.qml)
        set_source_files_properties(src/plugins/sftp/SftpConnectionsUi.qml PROPERTIES QT_RESOURCE_ALIAS SftpConnectionsUi.qml)
        set_source_files_properties(src/plugins/sftp/sftp.svg PROPERTIES QT_RESOURCE_ALIAS sftp.svg)
        qt_add_resources(fm_sftp_provider sftp_settings
            PREFIX "/sftp/settings"
            FILES src/plugins/sftp/SftpSettingsCard.qml src/plugins/sftp/SftpConnectionsUi.qml src/plugins/sftp/sftp.svg)
        target_include_directories(fm_sftp_provider PRIVATE src src/core)
        target_link_libraries(fm_sftp_provider PRIVATE Qt6::Core Qt6::Concurrent Qt6::Qml ssh fm PkgConfig::LIBSECRET)
        set_target_properties(fm_sftp_provider PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}")
        foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
            set_target_properties(fm_sftp_provider PROPERTIES
                LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}")
        endforeach()
    else()
        message(STATUS "libssh not found; SFTP provider will not be built.")
    endif()
endif()

set_source_files_properties(src/plugins/instagram/InstagramSettingsCard.qml
    PROPERTIES QT_RESOURCE_ALIAS InstagramSettingsCard.qml
)

qt_add_plugin(fm_instagram_provider
    CLASS_NAME InstagramFileProviderPlugin
    src/plugins/instagram/InstagramCache.cpp
    src/plugins/instagram/InstagramMediaParser.cpp
    src/plugins/instagram/InstagramProfileFetcher.cpp
    src/plugins/instagram/InstagramFetcher.cpp
    src/plugins/instagram/InstagramMediaCache.cpp
    src/plugins/instagram/InstagramPresentation.cpp
    src/plugins/instagram/InstagramFileProvider.cpp
    src/plugins/instagram/InstagramFileProviderPlugin.cpp
    src/plugins/instagram/InstagramFileProviderPlugin.h
    src/plugins/instagram/InstagramInternal.h
    src/plugins/instagram/InstagramNetwork.cpp
    src/plugins/instagram/InstagramPath.cpp
)

qt_add_resources(fm_instagram_provider instagram_settings_qml
    PREFIX "/instagram/settings"
    FILES
        src/plugins/instagram/InstagramSettingsCard.qml
)

target_include_directories(fm_instagram_provider PRIVATE src src/core)
target_link_libraries(fm_instagram_provider PRIVATE Qt6::Core Qt6::Concurrent Qt6::Network fm)
set_target_properties(fm_instagram_provider PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
)

foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(fm_instagram_provider PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )
endforeach()

if(HAS_TELEGRAM_PLUGIN)
    set_source_files_properties(src/plugins/telegram/TelegramSettingsCard.qml
        PROPERTIES QT_RESOURCE_ALIAS TelegramSettingsCard.qml
    )

    qt_add_plugin(fm_telegram_provider
        CLASS_NAME TelegramFileProviderPlugin
        src/plugins/telegram/TelegramAuth.cpp
        src/plugins/telegram/TelegramAuth.h
        src/plugins/telegram/TelegramCache.cpp
        src/plugins/telegram/TelegramCache.h
        src/plugins/telegram/TelegramClient.cpp
        src/plugins/telegram/TelegramClient.h
        src/plugins/telegram/TelegramFileProvider.h
        src/plugins/telegram/TelegramFileProvider.cpp
        src/plugins/telegram/TelegramFileProviderPlugin.cpp
        src/plugins/telegram/TelegramFileProviderPlugin.h
        src/plugins/telegram/TelegramPath.cpp
        src/plugins/telegram/TelegramPath.h
        src/plugins/telegram/TelegramPresentation.cpp
        src/plugins/telegram/TelegramPresentation.h
        src/plugins/telegram/TelegramTypes.h
    )

    qt_add_resources(fm_telegram_provider telegram_settings_qml
        PREFIX "/telegram/settings"
        FILES
            src/plugins/telegram/TelegramSettingsCard.qml
    )

    target_include_directories(fm_telegram_provider PRIVATE src src/core)
    target_link_libraries(fm_telegram_provider PRIVATE Qt6::Core Qt6::Concurrent fm ${FM_TELEGRAM_TDLIB_TARGET})
    target_compile_definitions(fm_telegram_provider PRIVATE HAS_TELEGRAM_PLUGIN)
    if(UNIX AND NOT APPLE)
        target_link_libraries(fm_telegram_provider PRIVATE PkgConfig::LIBSECRET)
        target_compile_definitions(fm_telegram_provider PRIVATE HAS_LIBSECRET)
    endif()
    set_target_properties(fm_telegram_provider PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )

    foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(fm_telegram_provider PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
        )
    endforeach()
endif()

set_source_files_properties(src/plugins/gdrive/GDriveSettingsCard.qml
    PROPERTIES QT_RESOURCE_ALIAS GDriveSettingsCard.qml
)

qt_add_plugin(fm_gdrive_provider
    CLASS_NAME GDriveFileProviderPlugin
    src/plugins/gdrive/GDriveAuth.cpp
    src/plugins/gdrive/GDriveAuth.h
    src/plugins/gdrive/GDriveCache.cpp
    src/plugins/gdrive/GDriveCache.h
    src/plugins/gdrive/GDriveExportPolicy.cpp
    src/plugins/gdrive/GDriveExportPolicy.h
    src/plugins/gdrive/GDriveEntryMapper.cpp
    src/plugins/gdrive/GDriveEntryMapper.h
    src/plugins/gdrive/GDriveApiClient.cpp
    src/plugins/gdrive/GDriveApiClient.h
    src/plugins/gdrive/GDriveFileProvider.cpp
    src/plugins/gdrive/GDriveFileProviderInternal.h
    src/plugins/gdrive/GDriveFileProviderPlugin.cpp
    src/plugins/gdrive/GDriveFileProviderPlugin.h
    src/plugins/gdrive/GDrivePath.cpp
    src/plugins/gdrive/GDrivePath.h
    src/plugins/gdrive/GDriveThumbnailLoader.cpp
    src/plugins/gdrive/GDriveThumbnailLoader.h
    src/plugins/gdrive/GDriveTransferClient.cpp
    src/plugins/gdrive/GDriveTransferClient.h
    src/plugins/gdrive/GDriveRequestPolicy.cpp
    src/plugins/gdrive/GDriveRequestPolicy.h
    src/plugins/gdrive/GDriveTypes.h
)

qt_add_resources(fm_gdrive_provider gdrive_settings_qml
    PREFIX "/gdrive/settings"
    FILES
        src/plugins/gdrive/GDriveSettingsCard.qml
)

target_include_directories(fm_gdrive_provider PRIVATE src src/core)
target_link_libraries(fm_gdrive_provider PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::NetworkAuth Qt6::Concurrent fm)
if(UNIX AND NOT APPLE)
    target_link_libraries(fm_gdrive_provider PRIVATE PkgConfig::LIBSECRET)
    target_compile_definitions(fm_gdrive_provider PRIVATE HAS_LIBSECRET)
endif()
set_target_properties(fm_gdrive_provider PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
)

foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(fm_gdrive_provider PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )
endforeach()

if(WIN32)
    target_link_libraries(fm_gdrive_provider PRIVATE Advapi32)
    add_custom_command(TARGET fm_gdrive_provider POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:Qt6::NetworkAuth>"
            "$<TARGET_FILE_DIR:fm>"
        COMMENT "Copying Qt NetworkAuth runtime for Google Drive provider..."
    )
endif()

if(HAS_MEGA_PLUGIN)
    set_source_files_properties(src/plugins/mega/MegaSettingsCard.qml
        PROPERTIES QT_RESOURCE_ALIAS MegaSettingsCard.qml
    )

    qt_add_plugin(fm_mega_provider
        CLASS_NAME MegaFileProviderPlugin
        src/plugins/mega/MegaAuth.cpp
        src/plugins/mega/MegaAuth.h
        src/plugins/mega/MegaFileProviderPlugin.cpp
        src/plugins/mega/MegaFileProviderPlugin.h
        src/plugins/mega/MegaFileProvider.cpp
        src/plugins/mega/MegaFileProvider.h
        src/plugins/mega/MegaProviderActions.cpp
        src/plugins/mega/MegaProviderActions.h
        src/plugins/mega/MegaProviderRuntime.cpp
        src/plugins/mega/MegaProviderRuntime.h
        src/plugins/mega/MegaPath.cpp
        src/plugins/mega/MegaPath.h
        src/plugins/mega/MegaPresentation.cpp
        src/plugins/mega/MegaPresentation.h
        src/plugins/mega/MegaCache.cpp
        src/plugins/mega/MegaCache.h
        src/plugins/mega/MegaClient.cpp
        src/plugins/mega/MegaClient.h
        src/plugins/mega/MegaClientInterface.h
        src/plugins/mega/MegaDiagnostics.cpp
        src/plugins/mega/MegaDiagnostics.h
        src/core/FileProvider.h
    )
    set_source_files_properties(src/core/FileProvider.h PROPERTIES SKIP_AUTOMOC OFF)

    qt_add_resources(fm_mega_provider mega_settings_qml
        PREFIX "/mega/settings"
        FILES
            src/plugins/mega/MegaSettingsCard.qml
    )

    target_include_directories(fm_mega_provider PRIVATE src src/core)
    target_link_libraries(fm_mega_provider PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Concurrent fm MEGA::SDKlib)
    target_compile_definitions(fm_mega_provider PRIVATE HAS_MEGA_PLUGIN)
    if(UNIX AND NOT APPLE)
        target_link_libraries(fm_mega_provider PRIVATE PkgConfig::LIBSECRET)
        target_compile_definitions(fm_mega_provider PRIVATE HAS_LIBSECRET)
    endif()
    if(WIN32)
        target_link_libraries(fm_mega_provider PRIVATE Advapi32)

        if(DEFINED FM_VCPKG_INSTALLED_DIR)
            foreach(FM_MEGA_DLL cares.dll icudt78.dll icuuc78.dll libcrypto-3-x64.dll libcurl.dll libsodium.dll libssl-3-x64.dll sqlite3.dll)
                add_custom_command(TARGET fm_mega_provider POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${FM_VCPKG_INSTALLED_DIR}/$<IF:$<CONFIG:Debug>,debug/bin,bin>/${FM_MEGA_DLL}"
                        $<TARGET_FILE_DIR:fm>
                    COMMENT "Copying ${FM_MEGA_DLL} to output folder..."
                )
            endforeach()
            if(FM_VCPKG_ZLIB_RELEASE_PATH OR FM_VCPKG_ZLIB_DEBUG_PATH)
                add_custom_command(TARGET fm_mega_provider POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "$<IF:$<CONFIG:Debug>,${FM_VCPKG_ZLIB_DEBUG_PATH},${FM_VCPKG_ZLIB_RELEASE_PATH}>"
                        $<TARGET_FILE_DIR:fm>
                    COMMENT "Copying zlib DLL to output folder..."
                )
            endif()
            add_custom_command(TARGET fm_mega_provider POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E rm -f
                    "$<TARGET_FILE_DIR:fm_mega_provider>/cares.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/icudt78.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/icuuc78.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/libcrypto-3-x64.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/libcurl.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/libsodium.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/libssl-3-x64.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/sqlite3.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/libz.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/libzd.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/z.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/zd.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/zlib1.dll"
                    "$<TARGET_FILE_DIR:fm_mega_provider>/zlibd1.dll"
                COMMENT "Cleaning up non-plugin DLLs from plugins directory..."
            )
        endif()
    endif()

    set_target_properties(fm_mega_provider PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )

    foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(fm_mega_provider PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
        )
    endforeach()
endif()

if(WIN32)
    qt_add_plugin(fm_portable_device_provider
        CLASS_NAME PortableDeviceFileProviderPlugin
        src/plugins/portable_device/PortableDeviceFileProviderPlugin.cpp
        src/plugins/portable_device/PortableDeviceFileProviderPlugin.h
        src/plugins/portable_device/PortableDevicePath.cpp
        src/plugins/portable_device/PortableDevicePath.h
        src/plugins/portable_device/PortableDeviceProvider.cpp
        src/plugins/portable_device/PortableDeviceProvider.h
    )

    target_include_directories(fm_portable_device_provider PRIVATE src src/core)
    target_link_libraries(fm_portable_device_provider PRIVATE Qt6::Core Qt6::Concurrent fm)
    set_target_properties(fm_portable_device_provider PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
    )

    foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(fm_portable_device_provider PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
        )
    endforeach()

    target_link_libraries(fm_portable_device_provider PRIVATE Ole32 PortableDeviceGuids)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(KF6KIO QUIET)
    if(KF6KIO_FOUND)
        qt_add_plugin(fm_portable_device_provider
            CLASS_NAME PortableDeviceFileProviderPlugin
            src/plugins/portable_device/PortableDeviceFileProviderPlugin.cpp
            src/plugins/portable_device/PortableDeviceFileProviderPlugin.h
            src/plugins/portable_device/PortableDevicePath.cpp
            src/plugins/portable_device/PortableDevicePath.h
            src/plugins/portable_device/PortableDeviceProvider.cpp
            src/plugins/portable_device/PortableDeviceProvider.h
        )

        target_include_directories(fm_portable_device_provider PRIVATE src src/core)
        target_link_libraries(fm_portable_device_provider PRIVATE Qt6::Core Qt6::Concurrent fm KF6::KIOCore)
        set_target_properties(fm_portable_device_provider PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            LIBRARY_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
            ARCHIVE_OUTPUT_DIRECTORY "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
        )

        foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
            set_target_properties(fm_portable_device_provider PROPERTIES
                RUNTIME_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
                LIBRARY_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_OUTPUT_DIR}"
                ARCHIVE_OUTPUT_DIRECTORY_${config} "${FM_PROVIDER_PLUGIN_IMPORT_DIR}"
            )
        endforeach()
    else()
        message(STATUS "Linux portable-device provider disabled: KF6KIO not found")
    endif()
endif()

if(BUILD_TESTING AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 REQUIRED COMPONENTS Test)
    if(TARGET fm_sftp_provider)
        target_sources(fm_sftp_provider PRIVATE tests/core/SftpQueueRegression.cpp)
        target_include_directories(fm_sftp_provider PRIVATE src/plugins/sftp)
        target_compile_definitions(fm_sftp_provider PRIVATE FM_SFTP_PROVIDER_TESTING WITH_SERVER)
        target_link_libraries(fm_sftp_provider PRIVATE Qt6::Test Qt6::Gui)
        target_compile_definitions(fm PRIVATE FM_ENABLE_SFTP_REGRESSION)
        set_source_files_properties(tests/core/SftpQueueRegression.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
        add_test(NAME sftp_transfer_regression
            COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen
                $<TARGET_FILE:fm> --sftp-transfer-regression)
        set_tests_properties(sftp_transfer_regression PROPERTIES TIMEOUT 120)
        add_test(NAME sftp_connections_ui_test
            COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen
                XDG_CONFIG_HOME=/tmp/fm-sftp-ui-ctest/config
                XDG_DATA_HOME=/tmp/fm-sftp-ui-ctest/data
                XDG_CACHE_HOME=/tmp/fm-sftp-ui-ctest/cache
                $<TARGET_FILE:fm> --navigation-gui-benchmark --sftp-ui)
        set_tests_properties(sftp_connections_ui_test PROPERTIES TIMEOUT 30)
        add_test(NAME sftp_creation_ui_test
            COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen
                XDG_CONFIG_HOME=/tmp/fm-sftp-create-ctest/config
                XDG_DATA_HOME=/tmp/fm-sftp-create-ctest/data
                XDG_CACHE_HOME=/tmp/fm-sftp-create-ctest/cache
                $<TARGET_FILE:fm> --navigation-gui-benchmark --sftp-create)
        set_tests_properties(sftp_creation_ui_test PROPERTIES TIMEOUT 60)
        add_test(NAME places_sidebar_ui_test
            COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen
                XDG_CONFIG_HOME=/tmp/fm-places-ui-ctest/config
                XDG_DATA_HOME=/tmp/fm-places-ui-ctest/data
                XDG_CACHE_HOME=/tmp/fm-places-ui-ctest/cache
                $<TARGET_FILE:fm> --navigation-gui-benchmark --places-ui)
        set_tests_properties(places_sidebar_ui_test PROPERTIES TIMEOUT 30)
        add_executable(sftp_client_test
            tests/core/SftpClientTest.cpp
            src/plugins/sftp/SftpPath.cpp
            src/plugins/sftp/SftpClient.cpp
            src/plugins/sftp/SftpFileProvider.cpp
            src/plugins/sftp/SftpFileProvider.h
            src/plugins/sftp/SftpConnectionController.cpp
            src/plugins/sftp/SftpConnectionController.h
            src/plugins/sftp/SftpProfiles.cpp
            src/plugins/sftp/SftpProfiles.h
            src/core/FileProvider.h
            src/plugins/sftp/SftpFileProviderPlugin.cpp
            src/plugins/sftp/SftpFileProviderPlugin.h
        )
        target_include_directories(sftp_client_test PRIVATE src/core src/plugins/sftp)
        target_compile_definitions(sftp_client_test PRIVATE WITH_SERVER FM_SFTP_TEST_CREDENTIALS)
        target_link_libraries(sftp_client_test PRIVATE Qt6::Core Qt6::Concurrent Qt6::Qml Qt6::Test ssh)
        set_target_properties(sftp_client_test PROPERTIES UNITY_BUILD OFF)
        add_test(NAME sftp_client_test COMMAND sftp_client_test)
        set_tests_properties(sftp_client_test PROPERTIES TIMEOUT 45)
    endif()
    target_sources(fm PRIVATE src/tools/PanelResizeBenchmark.cpp src/tools/PanelResizeBenchmark.h)
    target_link_libraries(fm PRIVATE Qt6::Test)
    target_compile_definitions(fm PRIVATE FM_ENABLE_RESIZE_BENCHMARK)
    add_executable(panel_resize_controller_test
        tests/core/PanelResizeControllerTest.cpp
        src/ui/PanelResizeController.cpp src/ui/PanelResizeController.h)
    target_include_directories(panel_resize_controller_test PRIVATE src/ui)
    target_link_libraries(panel_resize_controller_test PRIVATE Qt6::Test Qt6::Quick Qt6::Qml)
    add_test(NAME panel_resize_controller_test
        COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen
            QSG_RHI_BACKEND=software $<TARGET_FILE:panel_resize_controller_test>)

    add_executable(disk_usage_treemap_layout_test
        tests/core/DiskUsageTreemapLayoutTest.cpp
        src/ui/DiskUsageTreemapLayout.cpp
        src/ui/DiskUsageTreemapLayout.h
    )
    target_include_directories(disk_usage_treemap_layout_test PRIVATE src/ui)
    target_link_libraries(disk_usage_treemap_layout_test PRIVATE Qt6::Core)
    add_test(NAME disk_usage_treemap_layout_test COMMAND disk_usage_treemap_layout_test)

    add_executable(wallpaper_preview_controller_test
        tests/core/WallpaperPreviewControllerTest.cpp
        src/controllers/WallpaperPreviewController.cpp
        src/controllers/WallpaperPreviewController.h
        src/core/WallpaperSetter.cpp
        src/core/WallpaperSetter.h
    )
    target_include_directories(wallpaper_preview_controller_test PRIVATE src/controllers src/core)
    target_link_libraries(wallpaper_preview_controller_test PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
    add_test(NAME wallpaper_preview_controller_test
        COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen $<TARGET_FILE:wallpaper_preview_controller_test>)

    add_executable(folder_map_test
        src/core/LocalFileBadgeResolver.cpp src/core/LocalMountPointIndex.cpp
        src/models/DirectoryModelAlgorithms.cpp
        src/core/PathSemantics.cpp src/core/PathSemantics.h
        src/core/DirectoryChangeWatcher.cpp src/core/DirectoryChangeWatcher.h
        src/core/IconProvider.cpp src/core/IconProvider.h
        src/core/ArchiveSupport.cpp src/core/ArchiveSupport.h
        src/core/IsoSupport.cpp src/core/IsoSupport.h
        tests/core/FolderMapTest.cpp
        src/core/FileTypeIconResolver.cpp src/core/FileTypeIconResolver.h
        src/ui/foldermap/FolderMapItem.cpp src/ui/foldermap/FolderMapItem.h
        src/ui/foldermap/MapGpuProbe.cpp src/ui/foldermap/MapGpuProbe.h)
    if(WIN32)
        target_sources(folder_map_test PRIVATE src/core/WinDirectoryChangeWatcher.cpp src/core/WinDirectoryChangeWatcher.h)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_sources(folder_map_test PRIVATE src/core/LinuxDirectoryChangeWatcher.cpp src/core/LinuxDirectoryChangeWatcher.h)
    else()
        target_sources(folder_map_test PRIVATE src/core/QtDirectoryChangeWatcher.cpp src/core/QtDirectoryChangeWatcher.h)
    endif()
    target_include_directories(folder_map_test PRIVATE src/ui/foldermap src/core)
    target_link_libraries(folder_map_test PRIVATE Qt6::Test Qt6::Quick Qt6::Qml Qt6::Concurrent Qt6::GuiPrivate Qt6::QuickPrivate Qt6::Svg)
    target_link_libraries(folder_map_test PRIVATE ${FM_BIT7Z_TARGET})
    target_compile_definitions(folder_map_test PRIVATE HAS_UNOFFICIAL_BIT7Z)
    if(WIN32)
        target_link_libraries(folder_map_test PRIVATE Shell32 Comctl32 Ole32 Uuid)
    endif()
    qt_add_resources(folder_map_test folder_map_icons PREFIX "/qt/qml/FM" FILES
        qml/assets/filetypes-next/archive.svg qml/assets/filetypes-next/code.svg
        qml/assets/filetypes-next/document.svg qml/assets/filetypes-next/epub.svg
        qml/assets/filetypes-next/executable.svg qml/assets/filetypes-next/fb2.svg
        qml/assets/filetypes-next/folder.svg qml/assets/filetypes-next/font.svg
        qml/assets/filetypes-next/image.svg qml/assets/filetypes-next/music.svg
        qml/assets/filetypes-next/pdf.svg qml/assets/filetypes-next/presentation.svg
        qml/assets/filetypes-next/shortcut.svg qml/assets/filetypes-next/spreadsheet.svg
        qml/assets/filetypes-next/text.svg qml/assets/filetypes-next/video.svg
        qml/assets/icons-classic/folder.svg
        qml/assets/icons/badge-link-broken.svg qml/assets/icons/badge-link.svg
        qml/assets/icons/badge-lock.svg qml/assets/icons/badge-mount.svg
        qml/assets/icons/badge-archive.svg qml/assets/icons/badge-pinned.svg)
    add_test(NAME folder_map_test COMMAND ${CMAKE_COMMAND} -E env
        QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software $<TARGET_FILE:folder_map_test>)
    add_test(NAME folder_map_software_panel_test COMMAND ${CMAKE_COMMAND} -E env
        QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software $<TARGET_FILE:fm>
        --navigation-gui-benchmark --map)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME folder_map_startup_test COMMAND ${CMAKE_COMMAND}
            -DFM_EXECUTABLE=$<TARGET_FILE:fm>
            -DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/folder-map-startup-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/core/FolderMapStartupTest.cmake)
    endif()

    add_test(
        NAME navigation_benchmark_smoke
        COMMAND ${CMAKE_COMMAND} -E env
            QT_QPA_PLATFORM=offscreen
            XDG_CONFIG_HOME=/tmp/fm-navigation-benchmark-ctest
            $<TARGET_FILE:fm> --navigation-benchmark
    )
    set_tests_properties(navigation_benchmark_smoke PROPERTIES TIMEOUT 30)
    add_test(
        NAME navigation_benchmark_suite_smoke
        COMMAND ${CMAKE_COMMAND} -E env
            QT_QPA_PLATFORM=offscreen
            XDG_CONFIG_HOME=/tmp/fm-navigation-benchmark-suite-ctest
            $<TARGET_FILE:fm> --navigation-benchmark-suite --runs 3
    )
    set_tests_properties(navigation_benchmark_suite_smoke PROPERTIES TIMEOUT 60)
    add_test(
        NAME selection_benchmark_regression
        COMMAND ${CMAKE_COMMAND} -E env
            QT_QPA_PLATFORM=offscreen
            $<TARGET_FILE:fm> --navigation-benchmark-suite --selection --runs 2
    )
    set_tests_properties(selection_benchmark_regression PROPERTIES TIMEOUT 120)
    add_test(
        NAME navigation_gui_benchmark_smoke
        COMMAND ${CMAKE_COMMAND} -E env
            QT_QPA_PLATFORM=offscreen
            QSG_RHI_BACKEND=software
            XDG_CONFIG_HOME=/tmp/fm-navigation-gui-benchmark-ctest
            $<TARGET_FILE:fm> --navigation-gui-benchmark
    )
    set_tests_properties(navigation_gui_benchmark_smoke PROPERTIES TIMEOUT 60)
    add_test(NAME file_panel_hover_preview_test
        COMMAND ${CMAKE_COMMAND} -E env
            QT_QPA_PLATFORM=offscreen QSG_RHI_BACKEND=software
            XDG_CONFIG_HOME=/tmp/fm-hover-preview-ctest/config
            XDG_DATA_HOME=/tmp/fm-hover-preview-ctest/data
            XDG_CACHE_HOME=/tmp/fm-hover-preview-ctest/cache
            $<TARGET_FILE:fm> --navigation-gui-benchmark --hover-previews)
    set_tests_properties(file_panel_hover_preview_test PROPERTIES TIMEOUT 60)
    foreach(mode IN ITEMS 0 1 2)
        add_test(NAME panel_resize_geometry_${mode}
            COMMAND ${CMAKE_COMMAND} -E env
                QT_QPA_PLATFORM=offscreen QSG_RHI_BACKEND=software
                XDG_CONFIG_HOME=/tmp/fm-panel-resize-geometry-${mode}
                $<TARGET_FILE:fm> --navigation-gui-benchmark --resize
                --view-mode ${mode} --resize-runs 1 --check-resize-freeze)
        set_tests_properties(panel_resize_geometry_${mode} PROPERTIES TIMEOUT 30)
    endforeach()

    add_test(NAME panel_resize_brief_wide
        COMMAND ${CMAKE_COMMAND} -E env
            QT_QPA_PLATFORM=offscreen QSG_RHI_BACKEND=software
            XDG_CONFIG_HOME=/tmp/fm-panel-resize-brief-wide
            $<TARGET_FILE:fm> --navigation-gui-benchmark --resize --view-mode 2
            --resize-runs 1 --check-resize-freeze --check-brief-wide-resize)
    set_tests_properties(panel_resize_brief_wide PROPERTIES TIMEOUT 30)
    foreach(mode IN ITEMS 0 1 2)
        add_test(NAME file_panel_scrollbar_arrows_${mode}
            COMMAND ${CMAKE_COMMAND} -E env
                QT_QPA_PLATFORM=offscreen QSG_RHI_BACKEND=software
                XDG_CONFIG_HOME=/tmp/fm-panel-scrollbar-arrows-${mode}
                $<TARGET_FILE:fm> --navigation-gui-benchmark --resize
                --view-mode ${mode} --check-scrollbar-arrows)
        set_tests_properties(file_panel_scrollbar_arrows_${mode} PROPERTIES TIMEOUT 30)
    endforeach()

    add_test(
        NAME navigation_gui_benchmark_suite_smoke
        COMMAND ${CMAKE_COMMAND} -E env
            QT_QPA_PLATFORM=offscreen
            QSG_RHI_BACKEND=software
            XDG_CONFIG_HOME=/tmp/fm-navigation-gui-benchmark-suite-ctest
            $<TARGET_FILE:fm> --navigation-benchmark-suite --gui --runs 2
    )
    set_tests_properties(navigation_gui_benchmark_suite_smoke PROPERTIES TIMEOUT 120)
    add_test(
        NAME local_transfer_regression
        COMMAND ${CMAKE_COMMAND} -E env
            QT_QPA_PLATFORM=offscreen
            XDG_CONFIG_HOME=/tmp/fm-local-transfer-regression-ctest
            $<TARGET_FILE:fm> --local-transfer-regression
    )
    set_tests_properties(local_transfer_regression PROPERTIES TIMEOUT 30)

    add_executable(file_metadata_coordinator_test
        tests/core/FileMetadataCoordinatorTest.cpp
        src/controllers/FileMetadataCoordinator.cpp
        src/controllers/FileMetadataCoordinator.h
    )
    target_include_directories(file_metadata_coordinator_test PRIVATE src/controllers src/core)
    target_compile_definitions(file_metadata_coordinator_test PRIVATE FM_FILE_METADATA_COORDINATOR_TEST)
    target_link_libraries(file_metadata_coordinator_test PRIVATE Qt6::Core Qt6::Concurrent)
    add_test(NAME file_metadata_coordinator_test COMMAND file_metadata_coordinator_test)

    add_executable(plugin_settings_ui_test
        tests/core/PluginSettingsUiTest.cpp
        src/core/PluginSettingsUi.cpp
        src/core/PluginSettingsUi.h
    )
    target_include_directories(plugin_settings_ui_test PRIVATE src/core)
    target_link_libraries(plugin_settings_ui_test PRIVATE Qt6::Core)
    add_test(NAME plugin_settings_ui_test COMMAND plugin_settings_ui_test)

    add_executable(text_decoration_plugin_lifecycle_test
        tests/core/TextDecorationPluginLifecycleTest.cpp
        src/core/FileProviderPluginRegistry.cpp
        src/core/FileProviderPluginRegistry.h
        src/core/PluginSettingsUi.cpp
        src/core/PluginSettingsUi.h
    )
    target_include_directories(text_decoration_plugin_lifecycle_test PRIVATE src/core src)
    target_compile_definitions(text_decoration_plugin_lifecycle_test PRIVATE
        FM_CODE_HIGHLIGHTING_PLUGIN_PATH="$<TARGET_FILE:fm_code_highlighting_plugin>")
    target_link_libraries(text_decoration_plugin_lifecycle_test PRIVATE Qt6::Core Qt6::Gui)
    add_dependencies(text_decoration_plugin_lifecycle_test fm_code_highlighting_plugin)
    add_test(NAME text_decoration_plugin_lifecycle_test
             COMMAND text_decoration_plugin_lifecycle_test)

    add_executable(portable_device_path_test
        tests/core/PortableDevicePathTest.cpp
        src/plugins/portable_device/PortableDevicePath.cpp
        src/plugins/portable_device/PortableDevicePath.h
    )
    target_include_directories(portable_device_path_test PRIVATE src/plugins/portable_device)
    target_link_libraries(portable_device_path_test PRIVATE Qt6::Core)
    add_test(NAME portable_device_path_test COMMAND portable_device_path_test)

    add_executable(linux_device_monitor_test
        tests/core/LinuxDeviceMonitorTest.cpp
        src/core/LinuxDeviceMonitor.cpp
        src/core/LinuxDeviceMonitor.h
    )
    target_include_directories(linux_device_monitor_test PRIVATE src/core)
    target_link_libraries(linux_device_monitor_test PRIVATE Qt6::Core Qt6::DBus)
    add_test(NAME linux_device_monitor_test COMMAND linux_device_monitor_test)

    add_executable(linux_transfer_policy_test
        tests/core/LinuxTransferPolicyTest.cpp
        src/core/LinuxTransferPolicy.cpp
        src/core/LinuxTransferPolicy.h
        src/core/DriveUtils.cpp
        src/core/DriveUtils.h
    )
    target_include_directories(linux_transfer_policy_test PRIVATE src/core)
    target_link_libraries(linux_transfer_policy_test PRIVATE Qt6::Core)
    add_test(NAME linux_transfer_policy_test COMMAND linux_transfer_policy_test)

    add_executable(linux_taskbar_progress_test
        tests/core/LinuxTaskbarProgressTest.cpp
        src/platform/LinuxTaskbarProgressProtocol.h
    )
    target_include_directories(linux_taskbar_progress_test PRIVATE src/platform)
    target_link_libraries(linux_taskbar_progress_test PRIVATE Qt6::Core)
    add_test(NAME linux_taskbar_progress_test COMMAND linux_taskbar_progress_test)

    add_executable(linux_file_manager1_test
        tests/core/LinuxFileManager1Test.cpp
        src/platform/LinuxFileManager1Protocol.h
    )
    target_include_directories(linux_file_manager1_test PRIVATE src/platform)
    target_link_libraries(linux_file_manager1_test PRIVATE Qt6::Core)
    add_test(NAME linux_file_manager1_test COMMAND linux_file_manager1_test)

    add_executable(linux_service_menu_test
        tests/core/LinuxServiceMenuTest.cpp
        src/platform/LinuxServiceMenuBackend.cpp
        src/platform/LinuxServiceMenuBackend.h
    )
    target_include_directories(linux_service_menu_test PRIVATE src/platform)
    target_link_libraries(linux_service_menu_test PRIVATE Qt6::Core)
    add_test(NAME linux_service_menu_test COMMAND linux_service_menu_test)

    add_executable(inotify_directory_change_watcher_test
        tests/watchers/InotifyDirectoryChangeWatcherTest.cpp
        src/core/DirectoryChangeWatcher.cpp
        src/core/DirectoryChangeWatcher.h
        src/core/LinuxDirectoryChangeWatcher.cpp
        src/core/LinuxDirectoryChangeWatcher.h
    )
    target_include_directories(inotify_directory_change_watcher_test PRIVATE src/core)
    target_link_libraries(inotify_directory_change_watcher_test PRIVATE Qt6::Core)
    add_test(NAME inotify_directory_change_watcher_test COMMAND inotify_directory_change_watcher_test)

    add_executable(linux_root_traversal_test
        tests/scanners/LinuxRootTraversalTest.cpp
        src/core/LinuxFileEnumerator.cpp
        src/core/LinuxFileEnumerator.h
        src/core/DriveUtils.cpp
        src/core/DriveUtils.h
        src/core/ArchiveSupport.cpp
        src/core/ArchiveSupport.h
        src/core/LocalFileBadgeResolver.cpp
        src/core/LocalFileBadgeResolver.h
        src/core/LocalMountPointIndex.cpp
        src/core/LocalMountPointIndex.h
    )
    target_include_directories(linux_root_traversal_test PRIVATE src src/core)
    target_link_libraries(linux_root_traversal_test PRIVATE Qt6::Core)
    add_test(NAME linux_root_traversal_test COMMAND linux_root_traversal_test)

    add_executable(linux_file_access_resolver_test
        tests/core/LinuxFileAccessResolverTest.cpp
        src/core/FileAccessResolver.cpp
        src/core/FileAccessResolver.h
    )
    target_compile_definitions(linux_file_access_resolver_test PRIVATE FM_ACCESS_RESOLVER_LOCAL_ONLY)
    target_include_directories(linux_file_access_resolver_test PRIVATE src/core)
    target_link_libraries(linux_file_access_resolver_test PRIVATE Qt6::Core)
    add_test(NAME linux_file_access_resolver_test COMMAND linux_file_access_resolver_test)

    add_executable(batch_rename_engine_test
        tests/core/BatchRenameEngineTest.cpp
        src/core/BatchRenameEngine.cpp
        src/core/BatchRenameEngine.h
    )
    target_include_directories(batch_rename_engine_test PRIVATE src/core)
    target_link_libraries(batch_rename_engine_test PRIVATE Qt6::Core)
    add_test(NAME batch_rename_engine_test COMMAND batch_rename_engine_test)

    add_executable(batch_rename_session_test
        tests/core/BatchRenameSessionTest.cpp
        src/controllers/BatchRenameSession.cpp
        src/controllers/BatchRenameSession.h
        src/models/BatchRenameRuleModel.cpp
        src/models/BatchRenameRuleModel.h
        src/models/BatchRenamePreviewModel.cpp
        src/models/BatchRenamePreviewModel.h
        src/core/BatchRenameEngine.cpp
        src/core/BatchRenameEngine.h
    )
    target_include_directories(batch_rename_session_test PRIVATE src/core src/models src/controllers)
    target_link_libraries(batch_rename_session_test PRIVATE Qt6::Core Qt6::Qml)
    add_test(NAME batch_rename_session_test COMMAND batch_rename_session_test)

    add_executable(audio_tag_edit_model_test
        tests/core/AudioTagEditModelTest.cpp
        src/plugins/audio_tags/AudioTagEditModel.cpp
        src/plugins/audio_tags/AudioTagEditModel.h
    )
    target_include_directories(audio_tag_edit_model_test PRIVATE src/plugins/audio_tags)
    target_link_libraries(audio_tag_edit_model_test PRIVATE Qt6::Core)
    add_test(NAME audio_tag_edit_model_test COMMAND audio_tag_edit_model_test)

    if(FM_TAGLIB_AVAILABLE)
        add_executable(audio_tag_editor_session_test
            tests/core/AudioTagEditorSessionTest.cpp
            src/plugins/audio_tags/AudioTagEditorBackend.cpp
            src/plugins/audio_tags/AudioTagEditorBackend.h
            src/plugins/audio_tags/AudioTagEditModel.cpp
            src/plugins/audio_tags/AudioTagEditModel.h
            src/plugins/audio_tags/AudioTagEditorSession.cpp
            src/plugins/audio_tags/AudioTagEditorSession.h
            src/core/CleanupSubsystem.cpp
            src/core/CleanupSubsystem.h
        )
        target_include_directories(audio_tag_editor_session_test PRIVATE
            src src/core src/plugins/audio_tags ${FM_TAGLIB_INCLUDE_DIRS})
        target_link_libraries(audio_tag_editor_session_test PRIVATE
            Qt6::Core Qt6::Gui Qt6::Network Qt6::Concurrent fm)
        if(FM_TAGLIB_TARGET)
            target_link_libraries(audio_tag_editor_session_test PRIVATE ${FM_TAGLIB_TARGET})
        else()
            target_link_libraries(audio_tag_editor_session_test PRIVATE ${FM_TAGLIB_LIBRARIES})
        endif()
        target_compile_definitions(audio_tag_editor_session_test PRIVATE HAS_TAGLIB)
    add_test(NAME audio_tag_editor_session_test COMMAND audio_tag_editor_session_test)
    endif()

    add_executable(file_search_scanner_test
        tests/core/FileSearchScannerTest.cpp
        src/core/FileSearchScanner.cpp
        src/core/FileSearchScanner.h
    )
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_sources(file_search_scanner_test PRIVATE
            src/core/LinuxFileEnumerator.cpp
            src/core/LinuxFileEnumerator.h
            src/core/DriveUtils.cpp
            src/core/DriveUtils.h
            src/core/ArchiveSupport.cpp
            src/core/ArchiveSupport.h
            src/core/LocalFileBadgeResolver.cpp
            src/core/LocalFileBadgeResolver.h
            src/core/LocalMountPointIndex.cpp
            src/core/LocalMountPointIndex.h)
    endif()
    target_include_directories(file_search_scanner_test PRIVATE src/core src/models)
    target_link_libraries(file_search_scanner_test PRIVATE Qt6::Core)
    add_test(NAME file_search_scanner_test COMMAND file_search_scanner_test)

    add_executable(file_search_model_test
        tests/core/FileSearchModelTest.cpp
        src/models/FileSearchModel.cpp
        src/models/FileSearchModel.h
        src/core/DriveUtils.cpp
        src/core/DriveUtils.h
    )
    target_include_directories(file_search_model_test PRIVATE src/core src/models)
    target_link_libraries(file_search_model_test PRIVATE Qt6::Core)
    add_test(NAME file_search_model_test COMMAND file_search_model_test)

    add_executable(file_search_controller_test
        tests/core/FileSearchControllerTest.cpp
        src/controllers/FileSearchController.cpp
        src/controllers/FileSearchController.h
        src/core/FileSearchScanner.cpp
        src/core/FileSearchScanner.h
        src/core/ArchiveSupport.cpp
        src/core/ArchiveSupport.h
        src/core/DriveUtils.cpp
        src/core/DriveUtils.h
        src/models/FileSearchModel.cpp
        src/models/FileSearchModel.h
    )
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_sources(file_search_controller_test PRIVATE
            src/core/LinuxFileEnumerator.cpp
            src/core/LinuxFileEnumerator.h
            src/core/LocalFileBadgeResolver.cpp
            src/core/LocalFileBadgeResolver.h
            src/core/LocalMountPointIndex.cpp
            src/core/LocalMountPointIndex.h)
    endif()
    target_include_directories(file_search_controller_test PRIVATE src/controllers src/core src/models)
    target_link_libraries(file_search_controller_test PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME file_search_controller_test COMMAND file_search_controller_test)

    add_executable(path_semantics_test
        tests/core/PathSemanticsTest.cpp
        src/core/PathSemantics.cpp
        src/core/PathSemantics.h
    )
    target_include_directories(path_semantics_test PRIVATE src/core)
    target_link_libraries(path_semantics_test PRIVATE Qt6::Core)
    add_test(NAME path_semantics_test COMMAND path_semantics_test)

    add_executable(text_preview_reader_test
        tests/core/TextPreviewReaderTest.cpp
        src/preview/text/TextPreviewReader.cpp
        src/preview/text/TextPreviewReader.h
        src/preview/text/TextPreviewTypes.h
    )
    target_include_directories(text_preview_reader_test PRIVATE src)
    target_compile_definitions(text_preview_reader_test PRIVATE
        FM_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(text_preview_reader_test PRIVATE Qt6::Core)
    add_test(NAME text_preview_reader_test COMMAND text_preview_reader_test)

    add_executable(text_preview_controller_test
        tests/core/TextPreviewControllerTest.cpp
        src/preview/text/TextPreviewController.cpp
        src/preview/text/TextPreviewController.h
        src/preview/text/TextPreviewReader.cpp
        src/preview/text/TextPreviewReader.h
        src/preview/text/TextPreviewTypes.h
    )
    target_include_directories(text_preview_controller_test PRIVATE src)
    target_link_libraries(text_preview_controller_test PRIVATE Qt6::Core Qt6::Concurrent)
    add_test(NAME text_preview_controller_test COMMAND text_preview_controller_test)

    add_executable(code_highlighter_test
        tests/core/CodeHighlighterTest.cpp
        src/plugins/code_highlighting/CodeHighlighter.cpp
        src/plugins/code_highlighting/CodeHighlighter.h
        src/core/TextPreviewDecorationPlugin.h
    )
    target_include_directories(code_highlighter_test PRIVATE src)
    target_link_libraries(code_highlighter_test PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME code_highlighter_test COMMAND code_highlighter_test)

    add_executable(fm_document_view_visual_test
        tests/core/FmDocumentViewVisualTest.cpp
        src/ui/framework/FmDocumentViewVisual.cpp
        src/ui/framework/FmDocumentViewVisual.h
    )
    target_include_directories(fm_document_view_visual_test PRIVATE src)
    target_link_libraries(fm_document_view_visual_test PRIVATE Qt6::Core Qt6::Gui Qt6::Quick)
    add_test(NAME fm_document_view_visual_test COMMAND fm_document_view_visual_test)
    set_tests_properties(fm_document_view_visual_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(file_panel_grid_wheel_test tests/core/FilePanelGridWheelTest.cpp)
    target_link_libraries(file_panel_grid_wheel_test PRIVATE Qt6::Gui Qt6::Quick)
    target_compile_definitions(file_panel_grid_wheel_test PRIVATE
        FM_GRID_WHEEL_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml/components/filepanel")
    add_test(NAME file_panel_grid_wheel_test COMMAND file_panel_grid_wheel_test)
    add_test(NAME file_panel_brief_wheel_test COMMAND file_panel_grid_wheel_test --brief)
    add_test(NAME file_panel_detailed_wheel_test COMMAND file_panel_grid_wheel_test --detailed)
    add_test(NAME file_panel_grid_wayland_wheel_test COMMAND file_panel_grid_wheel_test --wayland-wheel)
    add_test(NAME file_panel_brief_wayland_wheel_test COMMAND file_panel_grid_wheel_test --brief --wayland-wheel)
    add_test(NAME file_panel_detailed_wayland_wheel_test COMMAND file_panel_grid_wheel_test --detailed --wayland-wheel)
    set_tests_properties(file_panel_grid_wheel_test file_panel_brief_wheel_test
        file_panel_detailed_wheel_test file_panel_grid_wayland_wheel_test
        file_panel_brief_wayland_wheel_test file_panel_detailed_wayland_wheel_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)

    add_executable(framework_wheel_test
        tests/core/FrameworkWheelTest.cpp
        src/ui/framework/FmScrollBarVisual.cpp
        src/ui/framework/FmDocumentViewVisual.cpp
    )
    target_include_directories(framework_wheel_test PRIVATE src)
    target_link_libraries(framework_wheel_test PRIVATE Qt6::Gui Qt6::Quick)
    target_compile_definitions(framework_wheel_test PRIVATE FM_WHEEL_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME framework_wheel_test COMMAND framework_wheel_test)
    set_tests_properties(framework_wheel_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)

    add_executable(properties_preview_test
        tests/core/PropertiesPreviewTest.cpp
        src/controllers/PropertiesPreviewController.cpp
        src/preview/PropertiesImageProvider.cpp
    )
    target_include_directories(properties_preview_test PRIVATE src)
    target_link_libraries(properties_preview_test PRIVATE Qt6::Quick Qt6::Test)
    target_compile_definitions(properties_preview_test PRIVATE FM_PROPERTIES_PREVIEW_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME properties_preview_test COMMAND properties_preview_test)
    set_tests_properties(properties_preview_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 20)

    add_executable(fm_tab_bar_test
        tests/core/FmTabBarTest.cpp
        src/ui/framework/FmTabBarVisual.cpp
    )
    target_include_directories(fm_tab_bar_test PRIVATE src)
    target_link_libraries(fm_tab_bar_test PRIVATE Qt6::Quick Qt6::Test)
    target_compile_definitions(fm_tab_bar_test PRIVATE FM_TAB_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME fm_tab_bar_test COMMAND fm_tab_bar_test)
    set_tests_properties(fm_tab_bar_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 20)

    add_executable(properties_layout_test
        tests/core/PropertiesLayoutTest.cpp
        src/ui/PropertiesLayout.cpp
    )
    target_include_directories(properties_layout_test PRIVATE src)
    target_link_libraries(properties_layout_test PRIVATE Qt6::Core Qt6::Qml)
    add_test(NAME properties_layout_test COMMAND properties_layout_test)

    add_executable(file_space_usage_test
        tests/core/FileSpaceUsageTest.cpp
        src/core/FileSpaceUsage.cpp
    )
    target_include_directories(file_space_usage_test PRIVATE src/core)
    target_link_libraries(file_space_usage_test PRIVATE Qt6::Core)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(file_space_usage_test PRIVATE Qt6::DBus)
    endif()
    add_test(NAME file_space_usage_test COMMAND file_space_usage_test)

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME space_presentation_smoke
            COMMAND ${CMAKE_COMMAND} -E env
                QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
                XDG_CONFIG_HOME=/tmp/fm-space-smoke/config
                XDG_DATA_HOME=/tmp/fm-space-smoke/data
                XDG_CACHE_HOME=/tmp/fm-space-smoke/cache
                XDG_STATE_HOME=/tmp/fm-space-smoke/state
                $<TARGET_FILE:fm> --navigation-gui-benchmark --check-space-presentation)
        set_tests_properties(space_presentation_smoke PROPERTIES TIMEOUT 40)
    endif()

    add_executable(fm_menu_surface_test
        tests/core/FmMenuSurfaceTest.cpp
        src/ui/framework/FmMenuVisual.cpp
        src/ui/framework/FmMenuItemVisual.cpp
    )
    target_include_directories(fm_menu_surface_test PRIVATE src)
    target_link_libraries(fm_menu_surface_test PRIVATE Qt6::Quick Qt6::Test)
    target_compile_definitions(fm_menu_surface_test PRIVATE FM_MENU_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME fm_menu_surface_test COMMAND fm_menu_surface_test)
    set_tests_properties(fm_menu_surface_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 20)

    add_executable(file_action_policy_evaluator_test
        tests/core/FileActionPolicyEvaluatorTest.cpp
        src/core/FileActionPolicyEvaluator.cpp
        src/core/FileActionPolicyEvaluator.h
        src/core/PathSemantics.cpp
        src/core/PathSemantics.h
    )
    target_include_directories(file_action_policy_evaluator_test PRIVATE src/core)
    target_link_libraries(file_action_policy_evaluator_test PRIVATE Qt6::Core)
    add_test(NAME file_action_policy_evaluator_test COMMAND file_action_policy_evaluator_test)

    add_executable(local_file_badge_resolver_test
        tests/core/LocalFileBadgeResolverTest.cpp
        src/core/LocalFileBadgeResolver.cpp
        src/core/LocalFileBadgeResolver.h
        src/core/LocalMountPointIndex.cpp
        src/core/LocalMountPointIndex.h
        src/core/ArchiveSupport.cpp
        src/core/ArchiveSupport.h
    )
    target_include_directories(local_file_badge_resolver_test PRIVATE src/core)
    target_link_libraries(local_file_badge_resolver_test PRIVATE Qt6::Core)
    add_test(NAME local_file_badge_resolver_test COMMAND local_file_badge_resolver_test)

    if(HAS_FFMPEG_THUMBNAILS)
        add_executable(video_thumbnail_extractor_test
            tests/core/VideoThumbnailExtractorTest.cpp
            src/core/VideoThumbnailExtractor.cpp
            src/core/VideoThumbnailExtractor.h
        )
        set_source_files_properties(src/core/VideoThumbnailExtractor.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
        target_include_directories(video_thumbnail_extractor_test PRIVATE src/core)
        target_link_libraries(video_thumbnail_extractor_test PRIVATE Qt6::Core Qt6::Gui PkgConfig::FFMPEG_THUMBNAILS)
        add_test(NAME video_thumbnail_extractor_test COMMAND video_thumbnail_extractor_test)
    endif()

    add_executable(linux_launch_service_test
        tests/core/LinuxLaunchServiceTest.cpp
        src/core/LaunchService.cpp
        src/core/LaunchService.h
    )
    target_include_directories(linux_launch_service_test PRIVATE src/core)
    target_link_libraries(linux_launch_service_test PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME linux_launch_service_test COMMAND linux_launch_service_test)

    add_executable(open_with_service_test
        tests/core/OpenWithServiceTest.cpp
        src/core/OpenWithService.cpp
        src/core/OpenWithService.h
        src/core/LaunchService.cpp
        src/core/LaunchService.h
        src/platform/openwith/LinuxOpenWithBackend.cpp
        src/platform/openwith/LinuxOpenWithBackend.h
    )
    target_include_directories(open_with_service_test PRIVATE src/core src/platform/openwith)
    target_link_libraries(open_with_service_test PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME open_with_service_test COMMAND open_with_service_test)

    add_executable(folder_compare_scanner_test
        tests/core/FolderCompareScannerTest.cpp
        src/core/FolderCompareScanner.cpp
        src/core/FolderCompareScanner.h
        src/models/FolderCompareModel.cpp
        src/models/FolderCompareModel.h
        src/core/LinuxFileEnumerator.cpp
        src/core/LinuxFileEnumerator.h
        src/core/DriveUtils.cpp
        src/core/DriveUtils.h
        src/core/ArchiveSupport.cpp
        src/core/ArchiveSupport.h
        src/core/LocalFileBadgeResolver.cpp
        src/core/LocalFileBadgeResolver.h
        src/core/LocalMountPointIndex.cpp
        src/core/LocalMountPointIndex.h
    )
    target_include_directories(folder_compare_scanner_test PRIVATE src/core src/models)
    target_link_libraries(folder_compare_scanner_test PRIVATE Qt6::Core)
    add_test(NAME folder_compare_scanner_test COMMAND folder_compare_scanner_test)

    add_executable(linux_admin_broker_test
        tests/core/LinuxAdminBrokerTest.cpp
        src/core/LinuxAdminBroker.cpp
        src/core/LinuxAdminBroker.h
        src/core/LinuxAdminPolicy.cpp
        src/core/LinuxAdminPolicy.h
    )
    target_include_directories(linux_admin_broker_test PRIVATE src/core)
    target_link_libraries(linux_admin_broker_test PRIVATE Qt6::Core)
    add_test(NAME linux_admin_broker_test COMMAND linux_admin_broker_test)

    add_executable(linux_admin_helper_cli_test
        tests/core/LinuxAdminHelperCliTest.cpp
        src/core/LinuxAdminBroker.cpp
        src/core/LinuxAdminBroker.h
        src/core/LinuxAdminPolicy.cpp
        src/core/LinuxAdminPolicy.h
    )
    add_dependencies(linux_admin_helper_cli_test fm-admin-helper)
    target_include_directories(linux_admin_helper_cli_test PRIVATE src/core)
    target_link_libraries(linux_admin_helper_cli_test PRIVATE Qt6::Core)
    add_test(NAME linux_admin_helper_cli_test COMMAND linux_admin_helper_cli_test)

    add_executable(linux_admin_policy_test
        tests/core/LinuxAdminPolicyTest.cpp
        src/core/LinuxAdminPolicy.cpp
        src/core/LinuxAdminPolicy.h
    )
    target_include_directories(linux_admin_policy_test PRIVATE src/core)
    target_link_libraries(linux_admin_policy_test PRIVATE Qt6::Core)
    add_test(NAME linux_admin_policy_test COMMAND linux_admin_policy_test)

    add_executable(linux_admin_session_test
        tests/core/LinuxAdminSessionTest.cpp
        src/core/LinuxAdminSession.cpp
        src/core/LinuxAdminSession.h
    )
    target_include_directories(linux_admin_session_test PRIVATE src/core)
    target_link_libraries(linux_admin_session_test PRIVATE Qt6::Core)
    add_test(NAME linux_admin_session_test COMMAND linux_admin_session_test)

    add_executable(app_settings_controller_test
        tests/core/AppSettingsControllerTest.cpp
        src/controllers/AppSettingsController.cpp
        src/controllers/AppSettingsController.h
        src/controllers/ThemeController.cpp
        src/controllers/ThemeController.h
        tests/core/ArchiveSupportMock.cpp
    )
    target_include_directories(app_settings_controller_test PRIVATE src src/core src/controllers)
    target_link_libraries(app_settings_controller_test PRIVATE Qt6::Core Qt6::Gui Qt6::Qml)
    add_test(NAME app_settings_controller_test COMMAND app_settings_controller_test)

    add_executable(file_error_test
        tests/core/FileErrorTest.cpp
        src/core/FileError.cpp
        src/core/FileError.h
    )
    target_include_directories(file_error_test PRIVATE src/core)
    target_link_libraries(file_error_test PRIVATE Qt6::Core)
    add_test(NAME file_error_test COMMAND file_error_test)

    add_executable(history_manager_test
        tests/core/HistoryManagerTest.cpp
        src/core/HistoryManager.cpp
        src/core/HistoryManager.h
    )
    target_include_directories(history_manager_test PRIVATE src/core)
    target_link_libraries(history_manager_test PRIVATE Qt6::Core)
    add_test(NAME history_manager_test COMMAND history_manager_test)

    add_executable(file_entry_sort_policy_test
        tests/core/FileEntrySortPolicyTest.cpp
        src/core/FileEntrySortPolicy.h
    )
    target_include_directories(file_entry_sort_policy_test PRIVATE src/core)
    target_link_libraries(file_entry_sort_policy_test PRIVATE Qt6::Core)
    add_test(NAME file_entry_sort_policy_test COMMAND file_entry_sort_policy_test)

    add_executable(favorites_store_test
        tests/core/FavoritesStoreTest.cpp
        src/core/FavoritesStore.cpp
        src/core/FavoritesStore.h
    )
    target_include_directories(favorites_store_test PRIVATE src/core)
    target_link_libraries(favorites_store_test PRIVATE Qt6::Core)
    add_test(NAME favorites_store_test COMMAND favorites_store_test)

    add_executable(thumbnail_disk_cache_test
        tests/core/ThumbnailDiskCacheTest.cpp
        src/core/ThumbnailDiskCache.cpp
        src/core/ThumbnailDiskCache.h
    )
    target_include_directories(thumbnail_disk_cache_test PRIVATE src/core)
    target_link_libraries(thumbnail_disk_cache_test PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME thumbnail_disk_cache_test COMMAND thumbnail_disk_cache_test)

    add_executable(thumbnail_controller_test
        tests/core/ThumbnailControllerTest.cpp
        src/controllers/ThumbnailController.cpp
        src/controllers/ThumbnailController.h
        src/core/ThumbnailDiskCache.cpp
    )
    target_include_directories(thumbnail_controller_test PRIVATE src/core src/controllers)
    target_link_libraries(thumbnail_controller_test PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME thumbnail_controller_test COMMAND thumbnail_controller_test)

    add_executable(remote_preview_cache_test
        tests/core/RemotePreviewCacheTest.cpp
        src/preview/RemotePreviewCache.cpp
        src/core/CleanupSubsystem.cpp
        src/core/CleanupSubsystem.h
    )
    target_include_directories(remote_preview_cache_test PRIVATE src)
    target_link_libraries(remote_preview_cache_test PRIVATE Qt6::Core Qt6::Concurrent)
    add_test(NAME remote_preview_cache_test COMMAND remote_preview_cache_test)

    add_executable(preview_download_cancellation_test tests/core/PreviewDownloadCancellationTest.cpp)
    target_include_directories(preview_download_cancellation_test PRIVATE src/core)
    target_link_libraries(preview_download_cancellation_test PRIVATE Qt6::Core Qt6::Network)
    add_test(NAME preview_download_cancellation_test COMMAND preview_download_cancellation_test)

    add_executable(provider_preview_materializer_test
        tests/core/ProviderPreviewMaterializerTest.cpp
        src/preview/ProviderPreviewMaterializer.cpp
        src/preview/RemotePreviewCache.cpp
        src/core/CleanupSubsystem.cpp
        src/core/CleanupSubsystem.h
        src/core/FileProvider.h
    )
    target_include_directories(provider_preview_materializer_test PRIVATE src src/controllers)
    target_link_libraries(provider_preview_materializer_test PRIVATE Qt6::Core Qt6::Gui Qt6::Concurrent)
    add_test(NAME provider_preview_materializer_test COMMAND provider_preview_materializer_test)

    add_executable(gdrive_thumbnail_network_test
        tests/core/GDriveThumbnailNetworkTest.cpp
        src/plugins/gdrive/GDriveThumbnailLoader.cpp
    )
    target_include_directories(gdrive_thumbnail_network_test PRIVATE src/plugins/gdrive)
    target_link_libraries(gdrive_thumbnail_network_test PRIVATE Qt6::Core Qt6::Network Qt6::Concurrent)
    add_test(NAME gdrive_thumbnail_network_test COMMAND gdrive_thumbnail_network_test)
    set_tests_properties(gdrive_thumbnail_network_test PROPERTIES TIMEOUT 15)

    add_executable(folder_preview_controller_test
        tests/core/FolderPreviewControllerTest.cpp
        src/controllers/FolderPreviewController.cpp
        src/controllers/FolderPreviewController.h
    )
    target_include_directories(folder_preview_controller_test PRIVATE src/controllers)
    target_compile_definitions(folder_preview_controller_test PRIVATE FM_FOLDER_PREVIEW_CONTROLLER_TEST)
    target_link_libraries(folder_preview_controller_test PRIVATE Qt6::Core)
    add_test(NAME folder_preview_controller_test COMMAND folder_preview_controller_test)

    add_executable(debug_information_controller_test
        tests/core/DebugInformationControllerTest.cpp
        src/core/DebugReportSanitizer.cpp
        src/core/DebugReportSanitizer.h
        src/core/DebugReportFormatter.cpp
        src/core/DebugReportFormatter.h
    )
    target_include_directories(debug_information_controller_test PRIVATE src src/core src/controllers src/models)
    target_link_libraries(debug_information_controller_test PRIVATE Qt6::Core)
    add_test(NAME debug_information_controller_test COMMAND debug_information_controller_test)

    add_executable(cleanup_subsystem_test
        tests/core/CleanupSubsystemTest.cpp
        src/core/CleanupSubsystem.cpp
        src/core/CleanupSubsystem.h
    )
    target_include_directories(cleanup_subsystem_test PRIVATE src/core)
    target_link_libraries(cleanup_subsystem_test PRIVATE Qt6::Core Qt6::Concurrent)
    add_test(NAME cleanup_subsystem_test COMMAND cleanup_subsystem_test)

    add_executable(archive_operation_callbacks_test
        tests/core/ArchiveOperationCallbacksTest.cpp
        src/core/ArchiveOperationCallbacks.cpp
        src/core/ArchiveOperationCallbacks.h
    )
    target_include_directories(archive_operation_callbacks_test PRIVATE src/core)
    target_link_libraries(archive_operation_callbacks_test PRIVATE Qt6::Core)
    add_test(NAME archive_operation_callbacks_test COMMAND archive_operation_callbacks_test)

    add_executable(directory_model_algorithms_test
        tests/core/DirectoryModelAlgorithmsTest.cpp
        src/models/DirectoryModelAlgorithms.cpp
        src/models/DirectoryModelAlgorithms.h
        src/models/DirectoryWatchPolicy.cpp
        src/models/DirectoryWatchPolicy.h
        src/core/ArchiveSupport.cpp
        src/core/ArchiveSupport.h
        src/core/IsoSupport.cpp
        src/core/IsoSupport.h
    )
    target_include_directories(directory_model_algorithms_test PRIVATE src src/core src/models)
    target_link_libraries(directory_model_algorithms_test PRIVATE Qt6::Core Qt6::Qml)
    add_test(NAME directory_model_algorithms_test COMMAND directory_model_algorithms_test)

    add_executable(epub_preview_loader_test
        tests/plugins/books/EpubPreviewLoaderTest.cpp
        src/plugins/books/EpubPreviewLoader.cpp
        src/plugins/books/EpubPreviewLoader.h
    )
    target_include_directories(epub_preview_loader_test PRIVATE src/plugins/books)
    target_compile_definitions(epub_preview_loader_test PRIVATE FM_EPUB_PREVIEW_PARSER_ONLY)
    target_link_libraries(epub_preview_loader_test PRIVATE Qt6::Core)
    add_test(NAME epub_preview_loader_test COMMAND epub_preview_loader_test)

    add_executable(file_panel_interaction_policy_test
        tests/core/FilePanelInteractionPolicyTest.cpp
        src/core/FilePanelInteractionPolicy.cpp
        src/core/FilePanelInteractionPolicy.h
    )
    target_include_directories(file_panel_interaction_policy_test PRIVATE src/core)
    target_link_libraries(file_panel_interaction_policy_test PRIVATE Qt6::Core)
    add_test(NAME file_panel_interaction_policy_test COMMAND file_panel_interaction_policy_test)

    add_executable(file_entry_presentation_resolver_test
        tests/core/FileEntryPresentationResolverTest.cpp
        src/core/FileEntryPresentationResolver.cpp
        src/core/FileEntryPresentationResolver.h
        src/core/FileTypeIconResolver.cpp
        src/core/FileTypeIconResolver.h
    )
    target_include_directories(file_entry_presentation_resolver_test PRIVATE src src/core)
    target_link_libraries(file_entry_presentation_resolver_test PRIVATE Qt6::Core)
    add_test(NAME file_entry_presentation_resolver_test COMMAND file_entry_presentation_resolver_test)

    add_executable(provider_semantic_plumbing_test
        tests/core/ProviderSemanticPlumbingTest.cpp
        src/models/DirectoryModelSemanticRoles.cpp
        src/controllers/FilePanelLoadMorePolicy.cpp
    )
    target_include_directories(provider_semantic_plumbing_test PRIVATE src src/core src/models src/controllers)
    target_link_libraries(provider_semantic_plumbing_test PRIVATE Qt6::Core Qt6::Qml)
    add_test(NAME provider_semantic_plumbing_test COMMAND provider_semantic_plumbing_test)

    add_executable(provider_transfer_engine_test
        tests/core/ProviderTransferEngineTest.cpp
        src/core/OperationQueuePrivate.h
    )
    target_include_directories(provider_transfer_engine_test PRIVATE src src/core)
    target_link_libraries(provider_transfer_engine_test PRIVATE Qt6::Core Qt6::Qml)
    add_test(NAME provider_transfer_engine_test COMMAND provider_transfer_engine_test)

    add_executable(local_file_commit_test
        tests/core/LocalFileCommitTest.cpp
        src/core/LocalFileCommit.cpp
        src/core/LocalFileCommit.h
    )
    target_include_directories(local_file_commit_test PRIVATE src/core)
    target_link_libraries(local_file_commit_test PRIVATE Qt6::Core)
    add_test(NAME local_file_commit_test COMMAND local_file_commit_test)

    add_executable(provider_folder_size_calculator_test
        tests/core/ProviderFolderSizeCalculatorTest.cpp
        tests/core/FileProviderFactoryMock.cpp
        src/core/ProviderFolderSizeCalculator.cpp
        src/core/ProviderFolderSizeCalculator.h
        src/core/FileProvider.h
        src/core/FileProviderFactory.h
    )
    target_include_directories(provider_folder_size_calculator_test PRIVATE src src/core)
    target_link_libraries(provider_folder_size_calculator_test PRIVATE Qt6::Core)
    add_test(NAME provider_folder_size_calculator_test COMMAND provider_folder_size_calculator_test)

    add_executable(telegram_path_test
        tests/core/TelegramPathTest.cpp
        src/plugins/telegram/TelegramPath.cpp
        src/plugins/telegram/TelegramPath.h
        src/plugins/telegram/TelegramTypes.h
    )
    target_include_directories(telegram_path_test PRIVATE src src/core src/plugins/telegram)
    target_link_libraries(telegram_path_test PRIVATE Qt6::Core)
    add_test(NAME telegram_path_test COMMAND telegram_path_test)

    add_executable(instagram_path_test
        tests/core/InstagramPathTest.cpp
        src/plugins/instagram/InstagramPath.cpp
        src/plugins/instagram/InstagramPresentation.cpp
        src/plugins/instagram/InstagramInternal.h
    )
    target_include_directories(instagram_path_test PRIVATE src src/core src/plugins/instagram)
    target_link_libraries(instagram_path_test PRIVATE Qt6::Core)
    add_test(NAME instagram_path_test COMMAND instagram_path_test)

    add_executable(gdrive_path_test
        tests/core/GDrivePathTest.cpp
        src/plugins/gdrive/GDriveExportPolicy.cpp
        src/plugins/gdrive/GDriveExportPolicy.h
        src/plugins/gdrive/GDrivePath.cpp
        src/plugins/gdrive/GDrivePath.h
    )
    target_include_directories(gdrive_path_test PRIVATE src/plugins/gdrive)
    target_link_libraries(gdrive_path_test PRIVATE Qt6::Core)
    add_test(NAME gdrive_path_test COMMAND gdrive_path_test)

    if(HAS_TELEGRAM_PLUGIN)
        add_executable(telegram_provider_skeleton_test
            tests/core/TelegramProviderSkeletonTest.cpp
            src/core/FileProvider.h
            src/plugins/telegram/TelegramAuth.cpp
            src/plugins/telegram/TelegramAuth.h
            src/plugins/telegram/TelegramCache.cpp
            src/plugins/telegram/TelegramCache.h
            src/plugins/telegram/TelegramClient.cpp
            src/plugins/telegram/TelegramClient.h
            src/plugins/telegram/TelegramFileProvider.cpp
            src/plugins/telegram/TelegramFileProvider.h
            src/plugins/telegram/TelegramPath.cpp
            src/plugins/telegram/TelegramPath.h
            src/plugins/telegram/TelegramPresentation.cpp
            src/plugins/telegram/TelegramPresentation.h
            src/plugins/telegram/TelegramTypes.h
        )
        target_include_directories(telegram_provider_skeleton_test PRIVATE src src/core src/plugins/telegram)
        target_link_libraries(telegram_provider_skeleton_test PRIVATE Qt6::Core fm ${FM_TELEGRAM_TDLIB_TARGET})
        if(UNIX AND NOT APPLE)
            target_link_libraries(telegram_provider_skeleton_test PRIVATE PkgConfig::LIBSECRET)
            target_compile_definitions(telegram_provider_skeleton_test PRIVATE HAS_LIBSECRET)
        endif()
        add_test(NAME telegram_provider_skeleton_test COMMAND telegram_provider_skeleton_test)
    endif()

    if(HAS_MEGA_PLUGIN)
        add_executable(mega_path_test
            tests/core/MegaPathTest.cpp
            src/plugins/mega/MegaPath.cpp
            src/plugins/mega/MegaPath.h
        )
        target_include_directories(mega_path_test PRIVATE src src/core src/plugins/mega)
        target_link_libraries(mega_path_test PRIVATE Qt6::Core)
        add_test(NAME mega_path_test COMMAND mega_path_test)

        add_executable(mega_provider_public_link_test
            tests/core/MegaProviderPublicLinkTest.cpp
            src/plugins/mega/MegaAuth.cpp
            src/plugins/mega/MegaAuth.h
            src/plugins/mega/MegaFileProviderPlugin.cpp
            src/plugins/mega/MegaFileProviderPlugin.h
            src/plugins/mega/MegaFileProvider.cpp
            src/plugins/mega/MegaFileProvider.h
            src/plugins/mega/MegaProviderActions.cpp
            src/plugins/mega/MegaProviderActions.h
            src/plugins/mega/MegaProviderRuntime.cpp
            src/plugins/mega/MegaProviderRuntime.h
            src/plugins/mega/MegaClientInterface.h
            src/plugins/mega/MegaPath.cpp
            src/plugins/mega/MegaPath.h
            src/plugins/mega/MegaCache.cpp
            src/plugins/mega/MegaCache.h
            src/plugins/mega/MegaPresentation.cpp
            src/plugins/mega/MegaPresentation.h
            src/plugins/mega/MegaDiagnostics.cpp
            src/plugins/mega/MegaDiagnostics.h
            src/core/CleanupSubsystem.cpp
            src/core/CleanupSubsystem.h
            src/core/FileProvider.h
            src/core/FileTypeIconResolver.cpp
            src/core/FileTypeIconResolver.h
        )
        target_include_directories(mega_provider_public_link_test PRIVATE src src/core src/plugins/mega)
        target_compile_definitions(mega_provider_public_link_test PRIVATE FM_MEGA_PROVIDER_TESTING)
        target_link_libraries(mega_provider_public_link_test PRIVATE Qt6::Core Qt6::Gui Qt6::Concurrent MEGA::SDKlib)
        if(WIN32)
            target_link_libraries(mega_provider_public_link_test PRIVATE Advapi32)
        endif()
        add_test(NAME mega_provider_public_link_test COMMAND mega_provider_public_link_test)

        add_executable(mega_account_details_test
            tests/core/MegaAccountDetailsTest.cpp
            src/plugins/mega/MegaClient.cpp
            src/plugins/mega/MegaClient.h
            src/plugins/mega/MegaClientInterface.h
            src/plugins/mega/MegaAuth.cpp
            src/plugins/mega/MegaPath.cpp
            src/plugins/mega/MegaCache.cpp
            src/plugins/mega/MegaPresentation.cpp
            src/plugins/mega/MegaDiagnostics.cpp
            src/core/FileTypeIconResolver.cpp
        )
        target_include_directories(mega_account_details_test PRIVATE src src/core src/plugins/mega)
        target_link_libraries(mega_account_details_test PRIVATE Qt6::Core Qt6::Gui Qt6::Network MEGA::SDKlib)
        add_test(NAME mega_account_details_test COMMAND mega_account_details_test)
        add_test(NAME mega_client_shutdown_test COMMAND mega_account_details_test --shutdown-probe)
        set_tests_properties(mega_client_shutdown_test PROPERTIES TIMEOUT 15)
    endif()
endif()
