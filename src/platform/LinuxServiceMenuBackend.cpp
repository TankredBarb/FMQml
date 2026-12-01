#include "LinuxServiceMenuBackend.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QMimeType>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace {

struct ParsedActionBlock {
    QString key;
    QString name;
    QString icon;
    QString exec;
    QString tryExec;
    bool hidden = false;
    bool noDisplay = false;
};

struct ParsedServiceMenu {
    QString fileName;
    QString desktopFilePath;
    QString submenu;
    QString tryExec;
    QStringList actions;
    QStringList mimeTypes;
    QStringList excludeMimeTypes;
    QStringList protocols;
    QStringList onlyShowIn;
    QStringList notShowIn;
    int minUrls = 0;
    int maxUrls = 0;
    bool hidden = false;
    bool noDisplay = false;
    QHash<QString, ParsedActionBlock> actionBlocks;
};

struct TargetInfo {
    QString path;
    bool isDirectory = false;
    bool isExecutable = false;
    QMimeType mimeType;
};

bool parseDesktopBool(const QString &value)
{
    const QString lowered = value.trimmed().toLower();
    return lowered == QLatin1String("true") || lowered == QLatin1String("1");
}

QStringList splitDesktopList(const QString &value)
{
    return value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
}

QStringList splitDesktopMimeList(const QString &value)
{
    static const QRegularExpression separator(QStringLiteral("[;,]"));
    return value.split(separator, Qt::SkipEmptyParts);
}

bool tryExecAvailable(const QString &tryExec)
{
    const QString trimmed = tryExec.trimmed();
    if (trimmed.isEmpty()) {
        return true;
    }
    if (trimmed.contains(QLatin1Char('/'))) {
        const QFileInfo info(trimmed);
        return info.exists() && info.isExecutable();
    }
    return !QStandardPaths::findExecutable(trimmed).isEmpty();
}

bool matchesCurrentDesktop(const QStringList &onlyShowIn, const QStringList &notShowIn)
{
    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP")
                                     .split(QLatin1Char(':'), Qt::SkipEmptyParts);
    const auto matchesList = [&desktops](const QStringList &entries) {
        return std::any_of(entries.cbegin(), entries.cend(), [&desktops](const QString &entry) {
            return std::any_of(desktops.cbegin(), desktops.cend(), [&entry](const QString &desktop) {
                return entry.trimmed().compare(desktop.trimmed(), Qt::CaseInsensitive) == 0;
            });
        });
    };

    if (!onlyShowIn.isEmpty() && !matchesList(onlyShowIn)) {
        return false;
    }
    return !matchesList(notShowIn);
}

ParsedServiceMenu parseServiceMenuFile(const QString &filePath)
{
    ParsedServiceMenu menu;
    const QFileInfo fileInfo(filePath);
    menu.fileName = fileInfo.fileName();
    menu.desktopFilePath = fileInfo.absoluteFilePath();

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        menu.hidden = true;
        return menu;
    }

    enum class Section {
        None,
        DesktopEntry,
        DesktopAction
    };

    Section currentSection = Section::None;
    QString currentActionKey;

    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            const QString header = line.mid(1, line.size() - 2);
            if (header == QLatin1String("Desktop Entry")) {
                currentSection = Section::DesktopEntry;
                currentActionKey.clear();
            } else if (header.startsWith(QStringLiteral("Desktop Action "))) {
                currentSection = Section::DesktopAction;
                currentActionKey = header.mid(QStringLiteral("Desktop Action ").size()).trimmed();
                if (!currentActionKey.isEmpty() && !menu.actionBlocks.contains(currentActionKey)) {
                    ParsedActionBlock block;
                    block.key = currentActionKey;
                    menu.actionBlocks.insert(currentActionKey, block);
                }
            } else {
                currentSection = Section::None;
                currentActionKey.clear();
            }
            continue;
        }

        const int eqIndex = line.indexOf(QLatin1Char('='));
        if (eqIndex <= 0) {
            continue;
        }
        const QString key = line.left(eqIndex).trimmed();
        // Skip localized variants (e.g. Name[ru]) so UI labels remain consistently English.
        if (key.contains(QLatin1Char('['))) {
            continue;
        }
        const QString value = line.mid(eqIndex + 1).trimmed();

        if (currentSection == Section::DesktopEntry) {
            if (key == QLatin1String("Hidden")) {
                menu.hidden = parseDesktopBool(value);
            } else if (key == QLatin1String("NoDisplay")) {
                menu.noDisplay = parseDesktopBool(value);
            } else if (key == QLatin1String("Actions")) {
                menu.actions = splitDesktopList(value);
            } else if (key == QLatin1String("MimeType")
                       || key == QLatin1String("ServiceTypes")
                       || key == QLatin1String("X-KDE-ServiceTypes")) {
                const QStringList parts = splitDesktopMimeList(value);
                for (const QString &part : parts) {
                    const QString trimmed = part.trimmed();
                    if (!trimmed.isEmpty()
                        && trimmed != QLatin1String("KonqPopupMenu/Plugin")
                        && !menu.mimeTypes.contains(trimmed)) {
                        menu.mimeTypes.append(trimmed);
                    }
                }
            } else if (key == QLatin1String("ExcludeServiceTypes")
                       || key == QLatin1String("X-KDE-ExcludeServiceTypes")) {
                const QStringList parts = splitDesktopMimeList(value);
                for (const QString &part : parts) {
                    const QString trimmed = part.trimmed();
                    if (!trimmed.isEmpty() && !menu.excludeMimeTypes.contains(trimmed)) {
                        menu.excludeMimeTypes.append(trimmed);
                    }
                }
            } else if (key == QLatin1String("X-KDE-Submenu")) {
                menu.submenu = value;
            } else if (key == QLatin1String("TryExec")) {
                menu.tryExec = value;
            } else if (key == QLatin1String("X-KDE-Protocol")
                       || key == QLatin1String("X-KDE-Protocols")) {
                const QStringList parts = value.split(QRegularExpression(QStringLiteral("[;,]")), Qt::SkipEmptyParts);
                for (const QString &part : parts) {
                    menu.protocols.append(part.trimmed());
                }
            } else if (key == QLatin1String("OnlyShowIn")) {
                menu.onlyShowIn = splitDesktopList(value);
            } else if (key == QLatin1String("NotShowIn")) {
                menu.notShowIn = splitDesktopList(value);
            } else if (key == QLatin1String("X-KDE-MinNumberOfUrls")) {
                menu.minUrls = value.toInt();
            } else if (key == QLatin1String("X-KDE-MaxNumberOfUrls")) {
                menu.maxUrls = value.toInt();
            }
        } else if (currentSection == Section::DesktopAction && !currentActionKey.isEmpty()) {
            ParsedActionBlock &block = menu.actionBlocks[currentActionKey];
            if (key == QLatin1String("Name")) {
                block.name = value;
            } else if (key == QLatin1String("Icon")) {
                block.icon = value;
            } else if (key == QLatin1String("Exec")) {
                block.exec = value;
            } else if (key == QLatin1String("TryExec")) {
                block.tryExec = value;
            } else if (key == QLatin1String("Hidden")) {
                block.hidden = parseDesktopBool(value);
            } else if (key == QLatin1String("NoDisplay")) {
                block.noDisplay = parseDesktopBool(value);
            }
        }
    }

    return menu;
}

bool targetMatchesPattern(const TargetInfo &target, const QString &rawPattern)
{
    const QString pattern = rawPattern.trimmed();
    if (pattern.isEmpty()) {
        return false;
    }
    if (pattern == QLatin1String("all/all")) {
        return true;
    }
    if (pattern == QLatin1String("all/allfiles")) {
        return !target.isDirectory;
    }
    if (pattern == QLatin1String("inode/directory")) {
        return target.isDirectory;
    }
    if (target.isDirectory) {
        return false;
    }
    if (pattern == QLatin1String("application/x-executable")) {
        return target.isExecutable
            && (target.mimeType.inherits(QStringLiteral("application/x-executable"))
                || target.mimeType.inherits(QStringLiteral("application/x-sharedlib"))
                || target.mimeType.inherits(QStringLiteral("application/x-shellscript")));
    }
    if (pattern.endsWith(QStringLiteral("/*"))) {
        const QString prefix = pattern.chopped(1);
        if (target.mimeType.name().startsWith(prefix)) {
            return true;
        }
        const QStringList ancestors = target.mimeType.allAncestors();
        return std::any_of(ancestors.cbegin(), ancestors.cend(), [&prefix](const QString &ancestor) {
            return ancestor.startsWith(prefix);
        });
    }
    return target.mimeType.inherits(pattern);
}

bool menuMatchesTargets(const ParsedServiceMenu &menu, const QList<TargetInfo> &targets)
{
    if (menu.hidden || menu.noDisplay || menu.actions.isEmpty() || menu.mimeTypes.isEmpty()) {
        return false;
    }
    if (!matchesCurrentDesktop(menu.onlyShowIn, menu.notShowIn)) {
        return false;
    }
    if (!tryExecAvailable(menu.tryExec)) {
        return false;
    }
    if (!menu.protocols.isEmpty()) {
        const bool allowsFile = std::any_of(menu.protocols.cbegin(), menu.protocols.cend(), [](const QString &proto) {
            return proto.compare(QStringLiteral("file"), Qt::CaseInsensitive) == 0;
        });
        if (!allowsFile) {
            return false;
        }
    }
    const int count = static_cast<int>(targets.size());
    if (menu.minUrls > 0 && count < menu.minUrls) {
        return false;
    }
    if (menu.maxUrls > 0 && count > menu.maxUrls) {
        return false;
    }

    for (const TargetInfo &target : targets) {
        const bool included = std::any_of(menu.mimeTypes.cbegin(), menu.mimeTypes.cend(), [&target](const QString &pattern) {
            return targetMatchesPattern(target, pattern);
        });
        if (!included) {
            return false;
        }
        const bool excluded = std::any_of(menu.excludeMimeTypes.cbegin(), menu.excludeMimeTypes.cend(), [&target](const QString &pattern) {
            return targetMatchesPattern(target, pattern);
        });
        if (excluded) {
            return false;
        }
    }

    return true;
}

QStringList buildExpandedCommand(const ServiceMenuAction &action, const QStringList &pathsForInvocation)
{
    QStringList files;
    QStringList urls;
    QStringList dirs;
    QStringList names;
    files.reserve(pathsForInvocation.size());
    urls.reserve(pathsForInvocation.size());
    dirs.reserve(pathsForInvocation.size());
    names.reserve(pathsForInvocation.size());

    for (const QString &path : pathsForInvocation) {
        const QFileInfo info(path);
        files.append(info.absoluteFilePath());
        urls.append(QUrl::fromLocalFile(info.absoluteFilePath()).toString());
        dirs.append(info.absolutePath());
        names.append(info.fileName());
    }

    const QString firstFile = files.isEmpty() ? QString() : files.constFirst();
    const QString firstUrl = urls.isEmpty() ? QString() : urls.constFirst();
    const QString firstDir = dirs.isEmpty() ? QString() : dirs.constFirst();
    const QString firstName = names.isEmpty() ? QString() : names.constFirst();

    QStringList result;
    for (const QString &token : QProcess::splitCommand(action.exec)) {
        if (token == QLatin1String("%F")) {
            result.append(files);
            continue;
        }
        if (token == QLatin1String("%U")) {
            result.append(urls);
            continue;
        }
        if (token == QLatin1String("%D")) {
            result.append(dirs);
            continue;
        }
        if (token == QLatin1String("%N")) {
            result.append(names);
            continue;
        }
        if (token == QLatin1String("%i")) {
            if (!action.iconName.isEmpty()) {
                result.append({QStringLiteral("--icon"), action.iconName});
            }
            continue;
        }

        QString expanded;
        expanded.reserve(token.size());
        for (qsizetype i = 0; i < token.size(); ++i) {
            if (token.at(i) == QLatin1Char('%') && i + 1 < token.size()) {
                const QChar code = token.at(i + 1);
                switch (code.unicode()) {
                case '%':
                    expanded.append(QLatin1Char('%'));
                    ++i;
                    continue;
                case 'f':
                    expanded.append(firstFile);
                    ++i;
                    continue;
                case 'u':
                    expanded.append(firstUrl);
                    ++i;
                    continue;
                case 'd':
                    expanded.append(firstDir);
                    ++i;
                    continue;
                case 'n':
                    expanded.append(firstName);
                    ++i;
                    continue;
                case 'c':
                    expanded.append(action.text);
                    ++i;
                    continue;
                case 'k':
                    expanded.append(action.desktopFilePath);
                    ++i;
                    continue;
                default:
                    if (code.isLetter()) {
                        ++i;
                        continue;
                    }
                    break;
                }
            }
            expanded.append(token.at(i));
        }

        if (!expanded.isEmpty()) {
            result.append(expanded);
        }
    }
    return result;
}

} // namespace

QStringList LinuxServiceMenuBackend::defaultSearchDirectories()
{
    QStringList dataDirs;
    const QString xdgDataHome = qEnvironmentVariable("XDG_DATA_HOME");
    dataDirs.append(xdgDataHome.isEmpty()
                        ? QDir::home().filePath(QStringLiteral(".local/share"))
                        : xdgDataHome);
    const QString xdgDataDirs = qEnvironmentVariable("XDG_DATA_DIRS", QStringLiteral("/usr/local/share:/usr/share"));
    dataDirs.append(xdgDataDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts));
    dataDirs.removeDuplicates();

    QStringList searchDirs;
    for (const QString &dataDir : dataDirs) {
        searchDirs.append(QDir(dataDir).filePath(QStringLiteral("kio/servicemenus")));
    }
    for (const QString &dataDir : dataDirs) {
        searchDirs.append(QDir(dataDir).filePath(QStringLiteral("kservices5/ServiceMenus")));
    }
    searchDirs.removeDuplicates();
    return searchDirs;
}

QList<ServiceMenuAction> LinuxServiceMenuBackend::actionsForPaths(const QStringList &paths,
                                                                  const QStringList &searchDirectories)
{
    if (paths.isEmpty()) {
        return {};
    }

    QMimeDatabase mimeDb;
    QList<TargetInfo> targets;
    targets.reserve(paths.size());
    for (const QString &rawPath : paths) {
        const QString trimmed = rawPath.trimmed();
        if (trimmed.isEmpty() || trimmed.contains(QStringLiteral("://"))) {
            return {};
        }
        const QFileInfo info(trimmed);
        if (!info.exists()) {
            return {};
        }
        TargetInfo target;
        target.path = info.absoluteFilePath();
        target.isDirectory = info.isDir();
        target.isExecutable = !target.isDirectory && info.isExecutable();
        target.mimeType = target.isDirectory
            ? mimeDb.mimeTypeForName(QStringLiteral("inode/directory"))
            : mimeDb.mimeTypeForFile(info);
        targets.append(std::move(target));
    }

    const QStringList dirs = searchDirectories.isEmpty() ? defaultSearchDirectories() : searchDirectories;
    QSet<QString> seenFileNames;
    QList<ServiceMenuAction> result;

    for (const QString &dirPath : dirs) {
        const QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        QDirIterator it(dirPath, {QStringLiteral("*.desktop")}, QDir::Files);
        while (it.hasNext()) {
            const QString desktopPath = it.next();
            const QString fileName = QFileInfo(desktopPath).fileName();
            if (seenFileNames.contains(fileName)) {
                continue;
            }
            seenFileNames.insert(fileName);

            const ParsedServiceMenu menu = parseServiceMenuFile(desktopPath);
            if (!menuMatchesTargets(menu, targets)) {
                continue;
            }

            for (const QString &actionKey : menu.actions) {
                if (actionKey == QLatin1String("_SEPARATOR_")) {
                    continue;
                }
                const auto blockIt = menu.actionBlocks.constFind(actionKey);
                if (blockIt == menu.actionBlocks.cend()) {
                    continue;
                }
                const ParsedActionBlock &block = blockIt.value();
                if (block.hidden || block.noDisplay || block.exec.isEmpty()) {
                    continue;
                }
                if (!tryExecAvailable(block.tryExec)) {
                    continue;
                }

                ServiceMenuAction action;
                action.id = QStringLiteral("%1::%2").arg(fileName, actionKey);
                action.submenu = menu.submenu;
                const QString baseName = block.name.isEmpty() ? actionKey : block.name;
                action.text = menu.submenu.isEmpty()
                    ? baseName
                    : QStringLiteral("%1: %2").arg(menu.submenu, baseName);
                action.iconName = block.icon;
                action.desktopFilePath = menu.desktopFilePath;
                action.exec = block.exec;
                result.append(std::move(action));
            }
        }
    }

    std::sort(result.begin(), result.end(), [](const ServiceMenuAction &left, const ServiceMenuAction &right) {
        return left.text.localeAwareCompare(right.text) < 0;
    });
    return result;
}

QList<QStringList> LinuxServiceMenuBackend::expandExecCommands(const ServiceMenuAction &action,
                                                               const QStringList &paths)
{
    if (action.exec.trimmed().isEmpty() || paths.isEmpty()) {
        return {};
    }

    const QStringList tokens = QProcess::splitCommand(action.exec);
    const bool hasMultiToken = std::any_of(tokens.cbegin(), tokens.cend(), [](const QString &token) {
        return token == QLatin1String("%F")
            || token == QLatin1String("%U")
            || token == QLatin1String("%D")
            || token == QLatin1String("%N");
    });
    const bool hasSingleToken = std::any_of(tokens.cbegin(), tokens.cend(), [](const QString &token) {
        return token.contains(QStringLiteral("%f"))
            || token.contains(QStringLiteral("%u"))
            || token.contains(QStringLiteral("%d"))
            || token.contains(QStringLiteral("%n"));
    });

    QList<QStringList> commands;
    if (hasMultiToken || !hasSingleToken) {
        const QStringList cmd = buildExpandedCommand(action, paths);
        if (!cmd.isEmpty()) {
            commands.append(cmd);
        }
        return commands;
    }

    commands.reserve(paths.size());
    for (const QString &path : paths) {
        const QStringList cmd = buildExpandedCommand(action, {path});
        if (!cmd.isEmpty()) {
            commands.append(cmd);
        }
    }
    return commands;
}

ServiceMenuLaunchResult LinuxServiceMenuBackend::triggerAction(const QStringList &paths,
                                                               const QString &actionId,
                                                               const QStringList &searchDirectories)
{
    if (paths.isEmpty() || actionId.trimmed().isEmpty()) {
        return {false, QStringLiteral("No target selected for service action.")};
    }

    const QList<ServiceMenuAction> actions = actionsForPaths(paths, searchDirectories);
    const auto it = std::find_if(actions.cbegin(), actions.cend(), [&actionId](const ServiceMenuAction &candidate) {
        return candidate.id == actionId;
    });
    if (it == actions.cend()) {
        return {false, QStringLiteral("The selected action is no longer available.")};
    }

    const QList<QStringList> commands = expandExecCommands(*it, paths);
    if (commands.isEmpty()) {
        return {false, QStringLiteral("The selected action has no executable command.")};
    }

    const QFileInfo firstInfo(paths.constFirst());
    const QString defaultWorkingDir = firstInfo.isDir() ? firstInfo.absoluteFilePath() : firstInfo.absolutePath();
    for (int i = 0; i < commands.size(); ++i) {
        const QStringList &cmd = commands.at(i);
        QString workingDir = defaultWorkingDir;
        if (commands.size() == paths.size() && i < paths.size()) {
            const QFileInfo itemInfo(paths.at(i));
            workingDir = itemInfo.isDir() ? itemInfo.absoluteFilePath() : itemInfo.absolutePath();
        }
        if (!QProcess::startDetached(cmd.first(), cmd.sliced(1), workingDir)) {
            return {false, QStringLiteral("Could not start action: %1").arg(it->text)};
        }
    }

    return {true, {}};
}
