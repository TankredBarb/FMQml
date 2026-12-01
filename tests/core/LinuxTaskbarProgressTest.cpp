#include "LinuxTaskbarProgressProtocol.h"

#include <QDebug>
#include <QString>
#include <QVariantMap>

namespace {

int fail(const QString &message)
{
    qCritical().noquote() << message;
    return 1;
}

} // namespace

int main()
{
    using namespace LinuxTaskbarProgressProtocol;

    // Desktop entry normalization and Unity URI formatting
    if (desktopEntryNameFor(QString()) != QLatin1String("fm")
        || desktopEntryNameFor(QStringLiteral("   ")) != QLatin1String("fm")
        || desktopEntryNameFor(QStringLiteral("fm")) != QLatin1String("fm")
        || desktopEntryNameFor(QStringLiteral("fm.desktop")) != QLatin1String("fm")
        || desktopEntryNameFor(QStringLiteral("io.fmqml.fm.DESKTOP")) != QLatin1String("io.fmqml.fm")) {
        return fail(QStringLiteral("desktopEntryNameFor failed"));
    }

    if (desktopApplicationUriFor(QString()) != QLatin1String("application://fm.desktop")
        || desktopApplicationUriFor(QStringLiteral("fm.desktop")) != QLatin1String("application://fm.desktop")
        || desktopApplicationUriFor(QStringLiteral("io.fmqml.fm")) != QLatin1String("application://io.fmqml.fm.desktop")) {
        return fail(QStringLiteral("desktopApplicationUriFor failed"));
    }

    // Cancel-only capabilities (bit 0x0001 set when cancelable, suspend bit 0x0002 always clear)
    if (kdeJobCapabilities(true) != 0x0001
        || (kdeJobCapabilities(true) & 0x0002) != 0
        || kdeJobCapabilities(false) != 0) {
        return fail(QStringLiteral("kdeJobCapabilities failed"));
    }

    // Termination error codes
    if (kdeJobTerminationErrorCode(false, QString()) != KdeJobErrorNone
        || kdeJobTerminationErrorCode(false, QStringLiteral("   ")) != KdeJobErrorNone
        || kdeJobTerminationErrorCode(true, QString()) != KdeJobErrorKilled
        || kdeJobTerminationErrorCode(true, QStringLiteral("Cancelled")) != KdeJobErrorKilled
        || kdeJobTerminationErrorCode(false, QStringLiteral("Permission denied")) != KdeJobErrorFailed) {
        return fail(QStringLiteral("kdeJobTerminationErrorCode failed"));
    }

    // Destination URL handling for local paths vs virtual/remote providers
    if (localDestinationUrlString(QStringLiteral("/tmp/target")) != QLatin1String("file:///tmp/target")
        || !localDestinationUrlString(QString()).isEmpty()
        || !localDestinationUrlString(QStringLiteral("sftp://host/path")).isEmpty()
        || !localDestinationUrlString(QStringLiteral("mega://cloud/folder")).isEmpty()
        || !localDestinationUrlString(QStringLiteral("archive:///tmp/a.zip/sub")).isEmpty()) {
        return fail(QStringLiteral("localDestinationUrlString failed"));
    }

    // Indeterminate KDE job properties: omit "percent", omit "suspended", omit speed when < 1 B/s
    const QVariantMap indeterminateProps = buildKdeJobUpdateProperties(
        QStringLiteral("Extracting"),
        QStringLiteral("Preparing extraction..."),
        QStringLiteral("sftp://host/dir"),
        0.0,
        0,
        0,
        0.5);
    if (indeterminateProps.value(QStringLiteral("title")).toString() != QLatin1String("Extracting")
        || indeterminateProps.value(QStringLiteral("infoMessage")).toString() != QLatin1String("Preparing extraction...")
        || indeterminateProps.contains(QStringLiteral("destUrl"))
        || indeterminateProps.contains(QStringLiteral("percent"))
        || indeterminateProps.contains(QStringLiteral("processedItems"))
        || indeterminateProps.contains(QStringLiteral("totalItems"))
        || indeterminateProps.contains(QStringLiteral("speed"))
        || indeterminateProps.contains(QStringLiteral("suspended"))) {
        return fail(QStringLiteral("indeterminate buildKdeJobUpdateProperties failed"));
    }

    // Normal progress KDE job properties
    const QVariantMap normalProps = buildKdeJobUpdateProperties(
        QStringLiteral("Copying"),
        QStringLiteral("payload.bin"),
        QStringLiteral("/tmp/dest"),
        0.456,
        3,
        10,
        12582912.0);
    if (normalProps.value(QStringLiteral("title")).toString() != QLatin1String("Copying")
        || normalProps.value(QStringLiteral("infoMessage")).toString() != QLatin1String("payload.bin")
        || normalProps.value(QStringLiteral("destUrl")).toString() != QLatin1String("file:///tmp/dest")
        || normalProps.value(QStringLiteral("percent")).toUInt() != 46u
        || normalProps.value(QStringLiteral("processedItems")).toULongLong() != 3ULL
        || normalProps.value(QStringLiteral("totalItems")).toULongLong() != 10ULL
        || normalProps.value(QStringLiteral("speed")).toULongLong() != 12582912ULL
        || normalProps.contains(QStringLiteral("suspended"))) {
        return fail(QStringLiteral("normal buildKdeJobUpdateProperties failed"));
    }

    // Unity LauncherEntry deduplication
    if (!shouldSkipUnityUpdate(true, true, 0.25, 0.255)
        || shouldSkipUnityUpdate(true, true, 0.25, 0.27)
        || shouldSkipUnityUpdate(false, true, 0.25, 0.25)
        || shouldSkipUnityUpdate(true, false, 0.25, 0.25)
        || shouldSkipUnityUpdate(true, true, 0.995, 1.0)) {
        return fail(QStringLiteral("shouldSkipUnityUpdate failed"));
    }

    // Background-only KDE JobView gating
    if (shouldShowKdeJobView(false, true, true, false, false)
        || shouldShowKdeJobView(false, false, false, false, false)
        || shouldShowKdeJobView(true, true, false, true, true)
        || !shouldShowKdeJobView(true, true, false, true, false)
        || !shouldShowKdeJobView(true, true, true, true, true)
        || !shouldShowKdeJobView(true, false, false, false, true)
        || !shouldShowKdeJobView(true, true, false, false, true)) {
        return fail(QStringLiteral("shouldShowKdeJobView failed"));
    }

    // KDE JobView request/terminate hint builders
    if (!buildKdeJobRequestHints(false).isEmpty()
        || !buildKdeJobRequestHints(true).value(QStringLiteral("immediate")).toBool()
        || !buildKdeJobSilentTerminateHints().value(QStringLiteral("transient")).toBool()) {
        return fail(QStringLiteral("KDE JobView hint builders failed"));
    }

    return 0;
}
