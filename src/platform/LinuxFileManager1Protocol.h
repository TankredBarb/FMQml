#pragma once

#include <QDir>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace LinuxFileManager1Protocol {

inline constexpr auto FileManager1Service = "org.freedesktop.FileManager1";
inline constexpr auto FileManager1Path = "/org/freedesktop/FileManager1";
inline constexpr auto FileManager1Interface = "org.freedesktop.FileManager1";
inline constexpr auto FmInstanceService = "io.fmqml.fm.Instance";

inline QString localPathFromUriOrPath(const QString &input, const QString &baseDirectory = {})
{
    const QString trimmed = input.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    if (trimmed.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        const QUrl url(trimmed);
        if (!url.isValid() || !url.isLocalFile()) {
            return {};
        }
        return QDir::cleanPath(QDir::fromNativeSeparators(url.toLocalFile()));
    }

    if (trimmed.contains(QStringLiteral("://"))) {
        return {};
    }

    QString path = QDir::fromNativeSeparators(trimmed);
    if (QDir::isRelativePath(path) && !baseDirectory.trimmed().isEmpty()) {
        path = QDir(QDir::fromNativeSeparators(baseDirectory.trimmed())).absoluteFilePath(path);
    }
    return QDir::cleanPath(path);
}

inline QStringList extractCliTargetPaths(const QStringList &arguments, const QString &workingDirectory = {})
{
    QStringList paths;
    bool afterOptions = false;
    for (int i = 1; i < arguments.size(); ++i) {
        const QString &argument = arguments.at(i);
        if (!afterOptions && argument == QLatin1String("--")) {
            afterOptions = true;
            continue;
        }
        if (!afterOptions && argument.startsWith(QLatin1Char('-'))) {
            continue;
        }
        const QString resolved = localPathFromUriOrPath(argument, workingDirectory);
        if (!resolved.isEmpty() && !paths.contains(resolved)) {
            paths.append(resolved);
        }
    }
    return paths;
}

inline QStringList localPathsFromUris(const QStringList &uris)
{
    QStringList paths;
    for (const QString &uri : uris) {
        const QString resolved = localPathFromUriOrPath(uri);
        if (!resolved.isEmpty() && !paths.contains(resolved)) {
            paths.append(resolved);
        }
    }
    return paths;
}

} // namespace LinuxFileManager1Protocol
