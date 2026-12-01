#include "LinuxTaskbarProgress.h"
#include "LinuxTaskbarProgressProtocol.h"

#include "../core/IsoMountManager.h"
#include "../core/OperationQueue.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDebug>
#include <QEvent>
#include <QGuiApplication>
#include <QWindow>

#include <algorithm>
#include <cmath>

namespace {

constexpr int IsoErrorDisplayMs = 4000;
constexpr int KdeJobBackgroundShowDelayMs = 150;
constexpr qint64 KdeJobSpeedUpdateIntervalMs = 250;

bool kdeJobViewTraceEnabled()
{
    return qEnvironmentVariableIntValue("FM_KDE_JOBVIEW_TRACE") != 0;
}

QString operationTitleFor(OperationQueue::Type type)
{
    switch (type) {
    case OperationQueue::Type::Copy:
        return QStringLiteral("Copying");
    case OperationQueue::Type::Duplicate:
        return QStringLiteral("Duplicating");
    case OperationQueue::Type::Move:
        return QStringLiteral("Moving");
    case OperationQueue::Type::Delete:
        return QStringLiteral("Deleting");
    case OperationQueue::Type::Extract:
        return QStringLiteral("Extracting");
    case OperationQueue::Type::Compress:
        return QStringLiteral("Compressing");
    case OperationQueue::Type::CreateFolder:
        return QStringLiteral("Creating Folder");
    }
    return QStringLiteral("File Operation");
}

} // namespace

LinuxTaskbarProgress::LinuxTaskbarProgress(QObject *parent)
    : QObject(parent)
{
    m_isoErrorResetTimer.setSingleShot(true);
    m_isoErrorResetTimer.setInterval(IsoErrorDisplayMs);
    connect(&m_isoErrorResetTimer, &QTimer::timeout, this, [this]() {
        m_isoError = false;
        refresh();
    });

    m_kdeJobShowTimer.setSingleShot(true);
    m_kdeJobShowTimer.setInterval(KdeJobBackgroundShowDelayMs);
    connect(&m_kdeJobShowTimer, &QTimer::timeout, this, &LinuxTaskbarProgress::startKdeJobViewIfNeeded);

    if (qGuiApp) {
        connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState) {
            syncKdeJobView();
        });
    }
}

LinuxTaskbarProgress::~LinuxTaskbarProgress()
{
    m_isoErrorResetTimer.stop();
    m_kdeJobShowTimer.stop();
    if (m_window) {
        m_window->removeEventFilter(this);
    }
    if (m_kdeJobRequested || !m_kdeJobObjectPath.isEmpty()) {
        dismissKdeJobViewSilently();
    }
    setNoProgress();
}

void LinuxTaskbarProgress::attachWindow(QWindow *window)
{
    if (m_window == window) {
        refresh();
        return;
    }

    if (m_window) {
        m_window->removeEventFilter(this);
        disconnect(m_window, nullptr, this, nullptr);
    }

    m_window = window;
    if (m_window) {
        m_window->installEventFilter(this);
        connect(m_window, &QWindow::visibleChanged, this, &LinuxTaskbarProgress::syncKdeJobView);
        connect(m_window, &QWindow::visibilityChanged, this, &LinuxTaskbarProgress::syncKdeJobView);
        connect(m_window, &QWindow::windowStateChanged, this, &LinuxTaskbarProgress::syncKdeJobView);
        connect(m_window, &QWindow::activeChanged, this, &LinuxTaskbarProgress::syncKdeJobView);
    }
    refresh();
}

bool LinuxTaskbarProgress::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window && event) {
        switch (event->type()) {
        case QEvent::Expose:
        case QEvent::Show:
        case QEvent::Hide:
        case QEvent::WindowStateChange:
            syncKdeJobView();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

void LinuxTaskbarProgress::setOperationQueue(OperationQueue *queue)
{
    if (m_queue == queue) {
        return;
    }
    if (m_queue) {
        disconnect(m_queue, nullptr, this, nullptr);
        finishActiveJob(JobSource::OperationQueue, false, {});
    }

    m_queue = queue;
    if (m_queue) {
        connect(m_queue, &OperationQueue::busyChanged, this, &LinuxTaskbarProgress::refresh);
        connect(m_queue, &OperationQueue::progressChanged, this, &LinuxTaskbarProgress::refresh);
        connect(m_queue, &OperationQueue::errorChanged, this, &LinuxTaskbarProgress::refresh);
        connect(m_queue, &OperationQueue::currentLabelChanged, this, [this]() {
            updateKdeJobView(false);
        });
        connect(m_queue, &OperationQueue::speedChanged, this, [this]() {
            updateKdeJobView(false);
        });
        connect(m_queue, &OperationQueue::operationStarted, this,
            [this](OperationQueue::Type type, const QStringList &, const QString &destination) {
                m_isoError = false;
                m_isoErrorResetTimer.stop();
                setActiveJob(JobSource::OperationQueue, operationTitleFor(type), destination, true);
            });
        connect(m_queue, &OperationQueue::operationFinishedDetailed, this,
            [this](OperationQueue::Type, const QStringList &, const QString &,
                   int, int, const QStringList &, bool aborted) {
                finishActiveJob(JobSource::OperationQueue, aborted, m_queue ? m_queue->error() : QString());
            });

        if (m_queue->busy()) {
            setActiveJob(JobSource::OperationQueue, QStringLiteral("File Operation"), {}, true);
        }
    }
    refresh();
}

void LinuxTaskbarProgress::setIsoMountManager(IsoMountManager *manager)
{
    if (m_isoMountManager == manager) {
        return;
    }
    if (m_isoMountManager) {
        disconnect(m_isoMountManager, nullptr, this, nullptr);
        m_isoActivity = false;
        m_isoError = false;
        m_isoErrorResetTimer.stop();
        finishActiveJob(JobSource::Iso, false, {});
    }

    m_isoMountManager = manager;
    if (m_isoMountManager) {
        connect(m_isoMountManager, &IsoMountManager::mountStarted, this, [this]() {
            m_isoError = false;
            m_isoErrorResetTimer.stop();
            m_isoActivity = true;
            if (!m_queue || !m_queue->busy()) {
                setActiveJob(JobSource::Iso, QStringLiteral("Mounting ISO"), {}, false);
            }
            refresh();
        });
        connect(m_isoMountManager, &IsoMountManager::unmountStarted, this, [this]() {
            m_isoError = false;
            m_isoErrorResetTimer.stop();
            m_isoActivity = true;
            if (!m_queue || !m_queue->busy()) {
                setActiveJob(JobSource::Iso, QStringLiteral("Unmounting ISO"), {}, false);
            }
            refresh();
        });
        connect(m_isoMountManager, &IsoMountManager::mountFinished, this,
            [this](const QString &, const QString &, bool success, const QString &error) {
                m_isoActivity = false;
                if (!success) {
                    m_isoError = true;
                    m_isoErrorResetTimer.start();
                }
                finishActiveJob(JobSource::Iso, false, success ? QString() : error);
                refresh();
            });
        connect(m_isoMountManager, &IsoMountManager::unmountFinished, this,
            [this](const QString &, bool success, const QString &error) {
                m_isoActivity = false;
                if (!success) {
                    m_isoError = true;
                    m_isoErrorResetTimer.start();
                }
                finishActiveJob(JobSource::Iso, false, success ? QString() : error);
                refresh();
            });
    }
    refresh();
}

void LinuxTaskbarProgress::refresh()
{
    if ((m_queue && !m_queue->error().isEmpty()) || m_isoError) {
        setError();
    } else if (m_queue && m_queue->busy()) {
        const double progress = m_queue->progress();
        if (progress > 0.0) {
            setNormalProgress(progress);
        } else {
            setIndeterminate();
        }
    } else if (m_isoActivity) {
        setIndeterminate();
    } else {
        setNoProgress();
    }

    syncKdeJobView();
}

void LinuxTaskbarProgress::setNoProgress()
{
    sendProgress(false, 0.0, false);
}

void LinuxTaskbarProgress::setIndeterminate()
{
    sendProgress(true, 0.0, false);
}

void LinuxTaskbarProgress::setNormalProgress(double progress)
{
    sendProgress(true, std::clamp(progress, 0.0, 1.0), false);
}

void LinuxTaskbarProgress::setError()
{
    sendProgress(false, 0.0, true);
}

void LinuxTaskbarProgress::sendProgress(bool visible, double progress, bool urgent)
{
    const State nextState = urgent
        ? State::Error
        : (visible ? (progress > 0.0 ? State::Normal : State::Indeterminate) : State::NoProgress);
    const double clamped = std::clamp(progress, 0.0, 1.0);
    if (LinuxTaskbarProgressProtocol::shouldSkipUnityUpdate(
            m_state == nextState,
            m_urgent == urgent,
            m_progress,
            clamped)) {
        return;
    }

    m_state = nextState;
    m_progress = clamped;
    m_urgent = urgent;

    QVariantMap properties;
    properties.insert(QStringLiteral("progress-visible"), visible);
    properties.insert(QStringLiteral("progress"), clamped);
    properties.insert(QStringLiteral("urgent"), urgent);

    QDBusMessage message = QDBusMessage::createSignal(
        QString::fromLatin1(LinuxTaskbarProgressProtocol::LauncherEntryPath),
        QString::fromLatin1(LinuxTaskbarProgressProtocol::LauncherEntryInterface),
        QString::fromLatin1(LinuxTaskbarProgressProtocol::LauncherEntrySignal));
    message << LinuxTaskbarProgressProtocol::desktopApplicationUriFor(QGuiApplication::desktopFileName())
            << properties;
    QDBusConnection::sessionBus().send(message);
}

bool LinuxTaskbarProgress::shouldShowKdeJobViewNow() const
{
    if (!m_window || m_activeSource == JobSource::None) {
        return false;
    }
    const bool visible = m_window->isVisible();
    const bool minimized = m_window->windowStates().testFlag(Qt::WindowMinimized)
        || m_window->visibility() == QWindow::Minimized;
    const bool exposed = m_window->isExposed();
    const bool appActive = qGuiApp
        ? (qGuiApp->applicationState() == Qt::ApplicationActive)
        : m_window->isActive();
    return LinuxTaskbarProgressProtocol::shouldShowKdeJobView(true, visible, minimized, exposed, appActive);
}

void LinuxTaskbarProgress::syncKdeJobView()
{
    const bool showNow = shouldShowKdeJobViewNow();
    if (kdeJobViewTraceEnabled() && m_window && m_activeSource != JobSource::None) {
        qInfo().noquote() << "[KdeJobView] sync"
                          << "showNow=" << showNow
                          << "visible=" << m_window->isVisible()
                          << "visibility=" << m_window->visibility()
                          << "states=" << m_window->windowStates()
                          << "exposed=" << m_window->isExposed()
                          << "winActive=" << m_window->isActive()
                          << "appState=" << (qGuiApp ? static_cast<int>(qGuiApp->applicationState()) : -1)
                          << "requested=" << m_kdeJobRequested
                          << "objectPath=" << m_kdeJobObjectPath;
    }

    if (!showNow) {
        m_kdeJobShowTimer.stop();
        if (m_kdeJobRequested || !m_kdeJobObjectPath.isEmpty()) {
            dismissKdeJobViewSilently();
        }
        return;
    }

    if (!m_kdeJobRequested && m_kdeJobObjectPath.isEmpty()) {
        if (!m_kdeJobShowTimer.isActive()) {
            m_kdeJobShowTimer.start();
        }
    } else if (!m_kdeJobObjectPath.isEmpty()) {
        updateKdeJobView(false);
    }
}

void LinuxTaskbarProgress::startKdeJobViewIfNeeded()
{
    if (shouldShowKdeJobViewNow() && !m_kdeJobRequested && m_kdeJobObjectPath.isEmpty()) {
        beginKdeJobView(true);
    }
}

void LinuxTaskbarProgress::setActiveJob(JobSource source,
                                        const QString &title,
                                        const QString &destination,
                                        bool cancelable)
{
    if (m_kdeJobRequested || !m_kdeJobObjectPath.isEmpty()) {
        dismissKdeJobViewSilently();
    }

    m_activeSource = source;
    m_activeTitle = title;
    m_activeDestination = destination;
    m_activeCancelable = cancelable;
    syncKdeJobView();
}

void LinuxTaskbarProgress::finishActiveJob(JobSource source, bool aborted, const QString &errorMessage)
{
    if (m_activeSource != source) {
        return;
    }

    m_kdeJobShowTimer.stop();
    m_activeSource = JobSource::None;
    m_activeTitle.clear();
    m_activeDestination.clear();
    m_activeCancelable = false;

    if (m_kdeJobRequested || !m_kdeJobObjectPath.isEmpty()) {
        endKdeJobView(aborted, errorMessage);
    }
}

void LinuxTaskbarProgress::beginKdeJobView(bool immediate)
{
    if (m_activeSource == JobSource::None || m_kdeJobRequested || !m_kdeJobObjectPath.isEmpty()) {
        return;
    }

    ++m_kdeJobGeneration;
    const quint64 generation = m_kdeJobGeneration;
    m_kdeJobRequested = true;
    m_kdeJobObjectPath.clear();

    m_lastKdeJobPercent = -2;
    m_lastKdeJobInfo.clear();
    m_lastKdeJobCompletedItems = -1;
    m_lastKdeJobTotalItems = -1;
    m_lastKdeJobSpeed = -1.0;
    m_kdeJobSpeedTimer.invalidate();

    QDBusMessage request = QDBusMessage::createMethodCall(
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewService),
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewServerPath),
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewServerV2Interface),
        QStringLiteral("requestView"));
    const QString desktopEntry = LinuxTaskbarProgressProtocol::desktopEntryNameFor(QGuiApplication::desktopFileName());
    const int capabilities = LinuxTaskbarProgressProtocol::kdeJobCapabilities(m_activeCancelable);
    const QVariantMap requestHints = LinuxTaskbarProgressProtocol::buildKdeJobRequestHints(immediate);
    request << desktopEntry << capabilities << requestHints;
    if (kdeJobViewTraceEnabled()) {
        qInfo().noquote() << "[KdeJobView] requestView"
                          << "generation=" << generation
                          << "desktopEntry=" << desktopEntry
                          << "capabilities=" << capabilities
                          << "hints=" << requestHints;
    }

    QDBusPendingCall pendingCall = QDBusConnection::sessionBus().asyncCall(request);
    auto *watcher = new QDBusPendingCallWatcher(pendingCall, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *finishedWatcher) {
        finishedWatcher->deleteLater();

        const QDBusPendingReply<QDBusObjectPath> reply(*finishedWatcher);
        if (!reply.isValid()) {
            if (kdeJobViewTraceEnabled()) {
                qInfo().noquote() << "[KdeJobView] requestView failed"
                                  << "generation=" << generation
                                  << "error=" << reply.error().message();
            }
            if (generation == m_kdeJobGeneration) {
                m_kdeJobRequested = false;
            }
            return;
        }

        const QString objectPath = reply.value().path();
        if (kdeJobViewTraceEnabled()) {
            qInfo().noquote() << "[KdeJobView] requestView reply"
                              << "generation=" << generation
                              << "objectPath=" << objectPath;
        }
        if (objectPath.isEmpty()) {
            if (generation == m_kdeJobGeneration) {
                m_kdeJobRequested = false;
            }
            return;
        }

        if (generation != m_kdeJobGeneration || !m_kdeJobRequested || !shouldShowKdeJobViewNow()) {
            if (generation == m_kdeJobGeneration) {
                m_kdeJobRequested = false;
            }
            const bool usePending = (generation == m_pendingTerminateGeneration);
            const quint32 errorCode = usePending
                ? m_pendingTerminateErrorCode
                : LinuxTaskbarProgressProtocol::KdeJobErrorKilled;
            const QString errorMessage = usePending
                ? m_pendingTerminateErrorMessage
                : QString();
            const QVariantMap hints = usePending
                ? m_pendingTerminateHints
                : LinuxTaskbarProgressProtocol::buildKdeJobSilentTerminateHints();
            sendKdeJobTerminate(objectPath, errorCode, errorMessage, hints);
            return;
        }

        m_kdeJobRequested = false;
        m_kdeJobObjectPath = objectPath;

        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.connect(
            QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewService),
            m_kdeJobObjectPath,
            QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewV3Interface),
            QStringLiteral("cancelRequested"),
            this,
            SLOT(onKdeJobCancelRequested()));
        bus.connect(
            QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewService),
            m_kdeJobObjectPath,
            QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewV3Interface),
            QStringLiteral("updateRequested"),
            this,
            SLOT(onKdeJobUpdateRequested()));

        updateKdeJobView(true);
    });
}

void LinuxTaskbarProgress::updateKdeJobView(bool forceFull)
{
    if (m_activeSource == JobSource::None || m_kdeJobObjectPath.isEmpty()) {
        return;
    }

    QString infoMessage;
    double progress = 0.0;
    int completedItems = 0;
    int totalItems = 0;
    double speedBps = 0.0;

    if (m_activeSource == JobSource::OperationQueue && m_queue) {
        infoMessage = m_queue->currentLabel();
        progress = m_queue->progress();
        completedItems = m_queue->completedItems();
        totalItems = m_queue->totalItems();
        speedBps = m_queue->speedBytesPerSecond();
    }

    const int percent = progress > 0.0
        ? std::clamp<int>(qRound(std::clamp(progress, 0.0, 1.0) * 100.0), 0, 100)
        : -1;
    const bool speedChanged = std::abs(speedBps - m_lastKdeJobSpeed) >= 1.0;

    if (!forceFull
        && percent == m_lastKdeJobPercent
        && infoMessage == m_lastKdeJobInfo
        && completedItems == m_lastKdeJobCompletedItems
        && totalItems == m_lastKdeJobTotalItems
        && (!speedChanged || (m_kdeJobSpeedTimer.isValid() && m_kdeJobSpeedTimer.elapsed() < KdeJobSpeedUpdateIntervalMs))) {
        return;
    }

    m_lastKdeJobPercent = percent;
    m_lastKdeJobInfo = infoMessage;
    m_lastKdeJobCompletedItems = completedItems;
    m_lastKdeJobTotalItems = totalItems;
    if (speedChanged || forceFull) {
        m_lastKdeJobSpeed = speedBps;
        m_kdeJobSpeedTimer.restart();
    }

    const QVariantMap properties = LinuxTaskbarProgressProtocol::buildKdeJobUpdateProperties(
        m_activeTitle,
        infoMessage,
        m_activeDestination,
        progress,
        completedItems,
        totalItems,
        speedBps);

    QDBusMessage message = QDBusMessage::createMethodCall(
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewService),
        m_kdeJobObjectPath,
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewV3Interface),
        QStringLiteral("update"));
    message << properties;
    QDBusConnection::sessionBus().send(message);
}

void LinuxTaskbarProgress::endKdeJobView(bool aborted, const QString &errorMessage)
{
    const quint32 errorCode = LinuxTaskbarProgressProtocol::kdeJobTerminationErrorCode(aborted, errorMessage);
    const QString trimmedError = aborted ? QString() : errorMessage.trimmed();
    terminateKdeJobView(errorCode, trimmedError, QVariantMap{});
}

void LinuxTaskbarProgress::dismissKdeJobViewSilently()
{
    terminateKdeJobView(
        LinuxTaskbarProgressProtocol::KdeJobErrorKilled,
        QString(),
        LinuxTaskbarProgressProtocol::buildKdeJobSilentTerminateHints());
}

void LinuxTaskbarProgress::terminateKdeJobView(quint32 errorCode,
                                               const QString &errorMessage,
                                               const QVariantMap &hints)
{
    if (kdeJobViewTraceEnabled()) {
        qInfo().noquote() << "[KdeJobView] terminate"
                          << "objectPath=" << m_kdeJobObjectPath
                          << "requested=" << m_kdeJobRequested
                          << "errorCode=" << errorCode
                          << "hints=" << hints;
    }
    if (!m_kdeJobObjectPath.isEmpty()) {
        disconnectKdeJobSignals(m_kdeJobObjectPath);
        sendKdeJobTerminate(m_kdeJobObjectPath, errorCode, errorMessage, hints);
        m_kdeJobObjectPath.clear();
    } else if (m_kdeJobRequested) {
        m_pendingTerminateGeneration = m_kdeJobGeneration;
        m_pendingTerminateErrorCode = errorCode;
        m_pendingTerminateErrorMessage = errorMessage;
        m_pendingTerminateHints = hints;
    }

    m_kdeJobRequested = false;
}

void LinuxTaskbarProgress::disconnectKdeJobSignals(const QString &objectPath)
{
    if (objectPath.isEmpty()) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.disconnect(
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewService),
        objectPath,
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewV3Interface),
        QStringLiteral("cancelRequested"),
        this,
        SLOT(onKdeJobCancelRequested()));
    bus.disconnect(
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewService),
        objectPath,
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewV3Interface),
        QStringLiteral("updateRequested"),
        this,
        SLOT(onKdeJobUpdateRequested()));
}

void LinuxTaskbarProgress::sendKdeJobTerminate(const QString &objectPath,
                                               quint32 errorCode,
                                               const QString &errorMessage,
                                               const QVariantMap &hints)
{
    if (objectPath.isEmpty()) {
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewService),
        objectPath,
        QString::fromLatin1(LinuxTaskbarProgressProtocol::KdeJobViewV3Interface),
        QStringLiteral("terminate"));
    message << errorCode << errorMessage << hints;
    QDBusConnection::sessionBus().send(message);
}

void LinuxTaskbarProgress::onKdeJobCancelRequested()
{
    if (m_activeCancelable
        && m_activeSource == JobSource::OperationQueue
        && m_queue
        && m_queue->busy()) {
        m_queue->cancel();
    }
}

void LinuxTaskbarProgress::onKdeJobUpdateRequested()
{
    updateKdeJobView(true);
}
