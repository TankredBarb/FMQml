#include "LinuxSleepInhibitor.h"

#include "../core/OperationQueue.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QVariantMap>

namespace {

constexpr int InhibitDelayMs = 2500;
constexpr auto PortalDesktopService = "org.freedesktop.portal.Desktop";
constexpr auto PortalDesktopPath = "/org/freedesktop/portal/desktop";
constexpr auto PortalInhibitInterface = "org.freedesktop.portal.Inhibit";
constexpr auto PortalRequestInterface = "org.freedesktop.portal.Request";
constexpr quint32 PortalInhibitSuspend = 4u;
constexpr quint32 PortalInhibitIdle = 8u;

constexpr auto PowerManagementService = "org.freedesktop.PowerManagement.Inhibit";
constexpr auto PowerManagementPath = "/org/freedesktop/PowerManagement/Inhibit";
constexpr auto PowerManagementInterface = "org.freedesktop.PowerManagement.Inhibit";

} // namespace

LinuxSleepInhibitor::LinuxSleepInhibitor(QObject *parent)
    : QObject(parent)
{
    m_delayTimer.setSingleShot(true);
    m_delayTimer.setInterval(InhibitDelayMs);
    connect(&m_delayTimer, &QTimer::timeout, this, &LinuxSleepInhibitor::acquireInhibit);
}

LinuxSleepInhibitor::~LinuxSleepInhibitor()
{
    m_delayTimer.stop();
    releaseInhibit();
}

void LinuxSleepInhibitor::setOperationQueue(OperationQueue *queue)
{
    if (m_queue == queue) {
        return;
    }
    if (m_queue) {
        disconnect(m_queue.data(), nullptr, this, nullptr);
    }

    m_queue = queue;
    if (m_queue) {
        connect(m_queue.data(), &OperationQueue::busyChanged,
                this, &LinuxSleepInhibitor::syncInhibitState);
    }
    syncInhibitState();
}

void LinuxSleepInhibitor::syncInhibitState()
{
    const bool busy = m_queue && m_queue->busy();
    if (!busy) {
        m_delayTimer.stop();
        releaseInhibit();
        return;
    }

    const bool activeOrPending = m_requested || !m_portalRequestPath.isEmpty() || m_hasPmCookie;
    if (!activeOrPending && !m_delayTimer.isActive()) {
        m_delayTimer.start();
    }
}

void LinuxSleepInhibitor::acquireInhibit()
{
    if (!m_queue || !m_queue->busy()) {
        return;
    }
    if (m_requested || !m_portalRequestPath.isEmpty() || m_hasPmCookie) {
        return;
    }
    if (!QDBusConnection::sessionBus().isConnected()) {
        return;
    }

    ++m_generation;
    const quint64 generation = m_generation;
    m_requested = true;

    QDBusMessage request = QDBusMessage::createMethodCall(
        QString::fromLatin1(PortalDesktopService),
        QString::fromLatin1(PortalDesktopPath),
        QString::fromLatin1(PortalInhibitInterface),
        QStringLiteral("Inhibit"));
    const QVariantMap options{{QStringLiteral("reason"), QStringLiteral("File operation in progress")}};
    request << QString() << (PortalInhibitSuspend | PortalInhibitIdle) << options;

    QDBusPendingCall pendingCall = QDBusConnection::sessionBus().asyncCall(request);
    auto *watcher = new QDBusPendingCallWatcher(pendingCall, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
        [this, generation](QDBusPendingCallWatcher *finishedWatcher) {
            finishedWatcher->deleteLater();

            const QDBusPendingReply<QDBusObjectPath> reply(*finishedWatcher);
            if (!reply.isValid() || reply.value().path().isEmpty()) {
                if (generation == m_generation && m_queue && m_queue->busy()) {
                    acquirePowerManagementInhibit(generation);
                } else if (generation == m_generation) {
                    m_requested = false;
                }
                return;
            }

            const QString objectPath = reply.value().path();
            if (generation != m_generation || !m_queue || !m_queue->busy()) {
                if (generation == m_generation) {
                    m_requested = false;
                }
                closePortalRequest(objectPath);
                return;
            }

            m_portalRequestPath = objectPath;
            m_requested = false;
        });
}

void LinuxSleepInhibitor::acquirePowerManagementInhibit(quint64 generation)
{
    if (generation != m_generation || !m_queue || !m_queue->busy()) {
        if (generation == m_generation) {
            m_requested = false;
        }
        return;
    }

    QDBusMessage request = QDBusMessage::createMethodCall(
        QString::fromLatin1(PowerManagementService),
        QString::fromLatin1(PowerManagementPath),
        QString::fromLatin1(PowerManagementInterface),
        QStringLiteral("Inhibit"));
    request << QStringLiteral("FM") << QStringLiteral("File operation in progress");

    QDBusPendingCall pendingCall = QDBusConnection::sessionBus().asyncCall(request);
    auto *watcher = new QDBusPendingCallWatcher(pendingCall, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
        [this, generation](QDBusPendingCallWatcher *finishedWatcher) {
            finishedWatcher->deleteLater();

            const QDBusPendingReply<quint32> reply(*finishedWatcher);
            if (!reply.isValid()) {
                if (generation == m_generation) {
                    m_requested = false;
                }
                return;
            }

            const quint32 cookie = reply.value();
            if (generation != m_generation || !m_queue || !m_queue->busy()) {
                if (generation == m_generation) {
                    m_requested = false;
                }
                unInhibitPowerManagement(cookie);
                return;
            }

            m_pmCookie = cookie;
            m_hasPmCookie = true;
            m_requested = false;
        });
}

void LinuxSleepInhibitor::releaseInhibit()
{
    ++m_generation;
    m_requested = false;

    if (!m_portalRequestPath.isEmpty()) {
        closePortalRequest(m_portalRequestPath);
        m_portalRequestPath.clear();
    }

    if (m_hasPmCookie) {
        unInhibitPowerManagement(m_pmCookie);
        m_hasPmCookie = false;
        m_pmCookie = 0;
    }
}

void LinuxSleepInhibitor::closePortalRequest(const QString &objectPath) const
{
    if (objectPath.isEmpty()) {
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(
        QString::fromLatin1(PortalDesktopService),
        objectPath,
        QString::fromLatin1(PortalRequestInterface),
        QStringLiteral("Close"));
    QDBusConnection::sessionBus().send(message);
}

void LinuxSleepInhibitor::unInhibitPowerManagement(quint32 cookie) const
{
    QDBusMessage message = QDBusMessage::createMethodCall(
        QString::fromLatin1(PowerManagementService),
        QString::fromLatin1(PowerManagementPath),
        QString::fromLatin1(PowerManagementInterface),
        QStringLiteral("UnInhibit"));
    message << cookie;
    QDBusConnection::sessionBus().send(message);
}
