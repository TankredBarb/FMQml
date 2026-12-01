#include "LinuxServiceMenuBackend.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>

#include <algorithm>

namespace {

int fail(const QString &message)
{
    qCritical().noquote() << message;
    return 1;
}

bool writeTextFile(const QString &path, const QByteArray &content, bool executable = false)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    if (file.write(content) != content.size()) {
        return false;
    }
    file.close();
    if (executable) {
        return file.setPermissions(file.permissions()
                                   | QFileDevice::ExeOwner
                                   | QFileDevice::ExeUser);
    }
    return true;
}

bool containsActionId(const QList<ServiceMenuAction> &actions, const QString &id)
{
    return std::any_of(actions.cbegin(), actions.cend(), [&id](const ServiceMenuAction &action) {
        return action.id == id;
    });
}

const ServiceMenuAction *findAction(const QList<ServiceMenuAction> &actions, const QString &id)
{
    for (const ServiceMenuAction &action : actions) {
        if (action.id == id) {
            return &action;
        }
    }
    return nullptr;
}

} // namespace

int main()
{
    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        return fail(QStringLiteral("Could not create temporary directory"));
    }

    const QString menusDir = tempDir.filePath(QStringLiteral("menus"));
    const QString overrideDir = tempDir.filePath(QStringLiteral("menus-override"));
    const QString targetsDir = tempDir.filePath(QStringLiteral("targets"));
    if (!QDir().mkpath(menusDir) || !QDir().mkpath(overrideDir) || !QDir().mkpath(targetsDir)) {
        return fail(QStringLiteral("Could not create fixture directories"));
    }

    const QString subFolder = QDir(targetsDir).filePath(QStringLiteral("folder"));
    if (!QDir().mkpath(subFolder)) {
        return fail(QStringLiteral("Could not create target folder"));
    }
    const QString textFile = QDir(targetsDir).filePath(QStringLiteral("notes.txt"));
    const QString textFile2 = QDir(targetsDir).filePath(QStringLiteral("todo.txt"));
    const QString pngFile = QDir(targetsDir).filePath(QStringLiteral("photo.png"));
    if (!writeTextFile(textFile, "hello\n")
        || !writeTextFile(textFile2, "world\n")
        || !writeTextFile(pngFile, "\x89PNG\r\n\x1a\n")) {
        return fail(QStringLiteral("Could not create target files"));
    }

    const QString shExecutable = QStandardPaths::findExecutable(QStringLiteral("sh"));
    if (shExecutable.isEmpty()) {
        return fail(QStringLiteral("sh executable not found"));
    }

    // 1. Directory-only action with X-KDE-MaxNumberOfUrls=1
    if (!writeTextFile(
            QDir(menusDir).filePath(QStringLiteral("dir_only.desktop")),
            QByteArray(
                "[Desktop Entry]\n"
                "Type=Service\n"
                "X-KDE-ServiceTypes=KonqPopupMenu/Plugin\n"
                "MimeType=inode/directory;\n"
                "X-KDE-MaxNumberOfUrls=1\n"
                "Actions=inspectDir;\n\n"
                "[Desktop Action inspectDir]\n"
                "Name=Inspect Folder\n"
                "Name[ru]=Проверка папки\n"
                "Icon=folder\n"
                "Exec=echo %u\n"))) {
        return fail(QStringLiteral("Could not write dir_only.desktop"));
    }

    // 2. Wildcard image/* with submenu and %F
    if (!writeTextFile(
            QDir(menusDir).filePath(QStringLiteral("images.desktop")),
            QByteArray(
                "[Desktop Entry]\n"
                "Type=Service\n"
                "MimeType=image/*;\n"
                "X-KDE-Submenu=Graphics\n"
                "X-KDE-Submenu[ru]=Графика\n"
                "Actions=resize;_SEPARATOR_;missingTry;\n\n"
                "[Desktop Action resize]\n"
                "Name=Resize Images\n"
                "TryExec=")
                + shExecutable.toUtf8()
                + QByteArray(
                    "\nExec=convert-mock %F\n\n"
                    "[Desktop Action missingTry]\n"
                    "Name=Missing Binary\n"
                    "TryExec=nonexistent_binary_fm_test_xyz\n"
                    "Exec=nonexistent_binary_fm_test_xyz %f\n"))) {
        return fail(QStringLiteral("Could not write images.desktop"));
    }

    // 3. all/allfiles vs hidden vs non-file protocol
    if (!writeTextFile(
            QDir(menusDir).filePath(QStringLiteral("files_all.desktop")),
            QByteArray(
                "[Desktop Entry]\n"
                "Type=Service\n"
                "MimeType=all/allfiles;\n"
                "Actions=hash;\n\n"
                "[Desktop Action hash]\n"
                "Name=Hash File\n"
                "Exec=sha256sum %f\n"))
        || !writeTextFile(
            QDir(menusDir).filePath(QStringLiteral("hidden.desktop")),
            QByteArray(
                "[Desktop Entry]\n"
                "Type=Service\n"
                "Hidden=true\n"
                "MimeType=all/all;\n"
                "Actions=nope;\n\n"
                "[Desktop Action nope]\n"
                "Name=Hidden Action\n"
                "Exec=true\n"))
        || !writeTextFile(
            QDir(menusDir).filePath(QStringLiteral("trash_only.desktop")),
            QByteArray(
                "[Desktop Entry]\n"
                "Type=Service\n"
                "X-KDE-Protocols=trash\n"
                "MimeType=all/all;\n"
                "Actions=emptyTrash;\n\n"
                "[Desktop Action emptyTrash]\n"
                "Name=Trash Only\n"
                "Exec=true\n"))) {
        return fail(QStringLiteral("Could not write fixture service menus"));
    }

    // 4. Comma-separated X-KDE-ServiceTypes (e.g. installfont.desktop style)
    if (!writeTextFile(
            QDir(menusDir).filePath(QStringLiteral("comma_servicetypes.desktop")),
            QByteArray(
                "[Desktop Entry]\n"
                "Type=Service\n"
                "X-KDE-ServiceTypes=KonqPopupMenu/Plugin,text/plain,text/markdown\n"
                "Actions=commaText;\n\n"
                "[Desktop Action commaText]\n"
                "Name=Comma MIME Action\n"
                "Exec=echo %f\n"))) {
        return fail(QStringLiteral("Could not write comma_servicetypes.desktop"));
    }

    // Override dir takes precedence by fileName
    if (!writeTextFile(
            QDir(overrideDir).filePath(QStringLiteral("files_all.desktop")),
            QByteArray(
                "[Desktop Entry]\n"
                "Type=Service\n"
                "MimeType=all/allfiles;\n"
                "Actions=hash;\n\n"
                "[Desktop Action hash]\n"
                "Name=Custom Hash\n"
                "Icon=document-edit\n"
                "Exec=custom-hash %d %n %% %f\n"))) {
        return fail(QStringLiteral("Could not write override files_all.desktop"));
    }

    const QStringList searchDirs{overrideDir, menusDir};

    // Directory target: should match dir_only, NOT files_all, NOT images, NOT hidden/trash_only
    const QList<ServiceMenuAction> dirActions = LinuxServiceMenuBackend::actionsForPaths({subFolder}, searchDirs);
    if (dirActions.size() != 1 || !containsActionId(dirActions, QStringLiteral("dir_only.desktop::inspectDir"))) {
        return fail(QStringLiteral("Directory actions mismatch"));
    }
    if (dirActions.constFirst().text != QLatin1String("Inspect Folder")) {
        return fail(QStringLiteral("Localized Name[ru] leaked into English label"));
    }

    // Two directories violate X-KDE-MaxNumberOfUrls=1
    if (!LinuxServiceMenuBackend::actionsForPaths({subFolder, targetsDir}, searchDirs).isEmpty()) {
        return fail(QStringLiteral("X-KDE-MaxNumberOfUrls=1 was not enforced"));
    }

    // PNG target: matches images.desktop::resize and override files_all.desktop::hash
    const QList<ServiceMenuAction> pngActions = LinuxServiceMenuBackend::actionsForPaths({pngFile}, searchDirs);
    if (pngActions.size() != 2) {
        return fail(QStringLiteral("PNG actions count mismatch"));
    }

    // Text target: matches comma-separated X-KDE-ServiceTypes and override files_all.desktop::hash
    const QList<ServiceMenuAction> textActions = LinuxServiceMenuBackend::actionsForPaths({textFile}, searchDirs);
    if (!containsActionId(textActions, QStringLiteral("comma_servicetypes.desktop::commaText"))
        || !containsActionId(textActions, QStringLiteral("files_all.desktop::hash"))) {
        return fail(QStringLiteral("Comma-separated X-KDE-ServiceTypes failed to match text/plain"));
    }
    const ServiceMenuAction *resizeAction = findAction(pngActions, QStringLiteral("images.desktop::resize"));
    const ServiceMenuAction *hashAction = findAction(pngActions, QStringLiteral("files_all.desktop::hash"));
    if (!resizeAction || !hashAction) {
        return fail(QStringLiteral("Expected PNG actions missing"));
    }
    if (resizeAction->text != QLatin1String("Graphics: Resize Images")) {
        return fail(QStringLiteral("Submenu formatting mismatch"));
    }
    if (hashAction->text != QLatin1String("Custom Hash")) {
        return fail(QStringLiteral("Override precedence mismatch"));
    }

    // Multi-file expansion (%F -> single invocation with all paths)
    const QList<QStringList> multiCmds = LinuxServiceMenuBackend::expandExecCommands(
        *resizeAction, {pngFile, textFile});
    const QStringList expectedMulti{
        QStringLiteral("convert-mock"),
        QFileInfo(pngFile).absoluteFilePath(),
        QFileInfo(textFile).absoluteFilePath(),
    };
    if (multiCmds.size() != 1 || multiCmds.constFirst() != expectedMulti) {
        return fail(QStringLiteral("Multi-file %F expansion failed"));
    }

    // Per-file expansion (%f -> one invocation per file, preserving %d, %n, %%)
    const QList<QStringList> singleCmds = LinuxServiceMenuBackend::expandExecCommands(
        *hashAction, {textFile, textFile2});
    if (singleCmds.size() != 2
        || singleCmds.at(0) != QStringList{QStringLiteral("custom-hash"),
                                           QFileInfo(textFile).absolutePath(),
                                           QStringLiteral("notes.txt"),
                                           QStringLiteral("%"),
                                           QFileInfo(textFile).absoluteFilePath()}
        || singleCmds.at(1) != QStringList{QStringLiteral("custom-hash"),
                                           QFileInfo(textFile2).absolutePath(),
                                           QStringLiteral("todo.txt"),
                                           QStringLiteral("%"),
                                           QFileInfo(textFile2).absoluteFilePath()}) {
        return fail(QStringLiteral("Single-file %f/%d/%n/%% expansion failed"));
    }

    // Cyrillic UTF-8 %u and literal %a in file names must stay intact while unknown %v is stripped
    const QString cyrillicDir = QDir(targetsDir).filePath(QStringLiteral("Документы"));
    if (!QDir().mkpath(cyrillicDir)) {
        return fail(QStringLiteral("Could not create Cyrillic target directory"));
    }
    const QString cyrillicFile = QDir(cyrillicDir).filePath(QStringLiteral("отчёт_%a.txt"));
    if (!writeTextFile(cyrillicFile, "utf8\n")) {
        return fail(QStringLiteral("Could not create Cyrillic target file"));
    }
    ServiceMenuAction cyrillicAction;
    cyrillicAction.text = QStringLiteral("Inspect");
    cyrillicAction.exec = QStringLiteral("tool %v --url %u --file %f");
    const QList<QStringList> cyrillicCmds = LinuxServiceMenuBackend::expandExecCommands(
        cyrillicAction, {cyrillicFile});
    const QStringList expectedCyrillic{
        QStringLiteral("tool"),
        QStringLiteral("--url"),
        QUrl::fromLocalFile(QFileInfo(cyrillicFile).absoluteFilePath()).toString(),
        QStringLiteral("--file"),
        QFileInfo(cyrillicFile).absoluteFilePath(),
    };
    if (cyrillicCmds.size() != 1 || cyrillicCmds.constFirst() != expectedCyrillic) {
        return fail(QStringLiteral("Cyrillic %u / literal %a expansion was corrupted"));
    }

    // Check real system KDE service menus if installed (e.g. filelight.desktop)
    if (QFileInfo::exists(QStringLiteral("/usr/share/kio/servicemenus/filelight.desktop"))
        && !QStandardPaths::findExecutable(QStringLiteral("filelight")).isEmpty()) {
        const QList<ServiceMenuAction> systemDirActions = LinuxServiceMenuBackend::actionsForPaths({subFolder});
        if (!containsActionId(systemDirActions, QStringLiteral("filelight.desktop::filelight"))) {
            return fail(QStringLiteral("Expected system filelight service menu for directory"));
        }
    }

    return 0;
}
