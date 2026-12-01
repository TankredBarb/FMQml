#pragma once

#include <QString>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

namespace LinuxTaskbarProgressProtocol {

inline constexpr auto LauncherEntryPath = "/com/canonical/Unity/LauncherEntry";
inline constexpr auto LauncherEntryInterface = "com.canonical.Unity.LauncherEntry";
inline constexpr auto LauncherEntrySignal = "Update";
inline constexpr double UnityProgressEpsilon = 0.01;

inline constexpr auto KdeJobViewService = "org.kde.kuiserver";
inline constexpr auto KdeJobViewServerPath = "/JobViewServer";
inline constexpr auto KdeJobViewServerV2Interface = "org.kde.JobViewServerV2";
inline constexpr auto KdeJobViewV3Interface = "org.kde.JobViewV3";

// Cancelable only (0x0001); suspend/pause (0x0002) is intentionally omitted.
inline constexpr int KdeJobCapabilityKillable = 0x0001;
inline constexpr quint32 KdeJobErrorNone = 0u;
inline constexpr quint32 KdeJobErrorKilled = 1u;
inline constexpr quint32 KdeJobErrorFailed = 100u;

inline QString desktopEntryNameFor(const QString &desktopFileName)
{
    QString trimmed = desktopFileName.trimmed();
    if (trimmed.endsWith(QStringLiteral(".desktop"), Qt::CaseInsensitive)) {
        trimmed.chop(8);
    }
    return trimmed.isEmpty() ? QStringLiteral("fm") : trimmed;
}

inline QString desktopApplicationUriFor(const QString &desktopFileName)
{
    return QStringLiteral("application://%1.desktop").arg(desktopEntryNameFor(desktopFileName));
}

inline int kdeJobCapabilities(bool cancelable)
{
    return cancelable ? KdeJobCapabilityKillable : 0;
}

inline quint32 kdeJobTerminationErrorCode(bool aborted, const QString &errorMessage)
{
    if (aborted) {
        return KdeJobErrorKilled;
    }
    if (!errorMessage.trimmed().isEmpty()) {
        return KdeJobErrorFailed;
    }
    return KdeJobErrorNone;
}

inline QString localDestinationUrlString(const QString &destination)
{
    const QString trimmed = destination.trimmed();
    if (trimmed.isEmpty() || trimmed.contains(QStringLiteral("://"))) {
        return {};
    }
    return QUrl::fromLocalFile(trimmed).toString();
}

inline QVariantMap buildKdeJobUpdateProperties(const QString &title,
                                               const QString &infoMessage,
                                               const QString &destination,
                                               double progress,
                                               int completedItems,
                                               int totalItems,
                                               double speedBytesPerSecond)
{
    QVariantMap properties;
    const QString trimmedTitle = title.trimmed();
    if (!trimmedTitle.isEmpty()) {
        properties.insert(QStringLiteral("title"), trimmedTitle);
    }

    const QString trimmedInfo = infoMessage.trimmed();
    if (!trimmedInfo.isEmpty()) {
        properties.insert(QStringLiteral("infoMessage"), trimmedInfo);
    }

    const QString destUrl = localDestinationUrlString(destination);
    if (!destUrl.isEmpty()) {
        properties.insert(QStringLiteral("destUrl"), destUrl);
    }

    if (progress > 0.0) {
        const double clamped = std::clamp(progress, 0.0, 1.0);
        const int percent = std::clamp<int>(qRound(clamped * 100.0), 0, 100);
        properties.insert(QStringLiteral("percent"), static_cast<quint32>(percent));
    }

    if (totalItems > 0) {
        properties.insert(QStringLiteral("processedItems"), static_cast<quint64>((std::max)(0, completedItems)));
        properties.insert(QStringLiteral("totalItems"), static_cast<quint64>(totalItems));
    }

    if (speedBytesPerSecond >= 1.0) {
        properties.insert(QStringLiteral("speed"), static_cast<quint64>(speedBytesPerSecond));
    }

    return properties;
}

inline bool shouldSkipUnityUpdate(bool sameState,
                                  bool sameUrgent,
                                  double previousProgress,
                                  double nextProgress)
{
    if (!sameState || !sameUrgent) {
        return false;
    }
    if (nextProgress >= 1.0 && previousProgress < 1.0) {
        return false;
    }
    return std::abs(previousProgress - nextProgress) < UnityProgressEpsilon;
}

inline bool shouldShowKdeJobView(bool hasActiveOperation,
                                 bool windowVisible,
                                 bool windowMinimized,
                                 bool windowExposed,
                                 bool applicationActive)
{
    return hasActiveOperation
        && (!windowVisible || windowMinimized || !windowExposed || !applicationActive);
}

inline QVariantMap buildKdeJobRequestHints(bool immediate)
{
    if (!immediate) {
        return {};
    }
    return QVariantMap{{QStringLiteral("immediate"), true}};
}

inline QVariantMap buildKdeJobSilentTerminateHints()
{
    return QVariantMap{{QStringLiteral("transient"), true}};
}

} // namespace LinuxTaskbarProgressProtocol
