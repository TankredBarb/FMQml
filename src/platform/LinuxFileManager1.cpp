#include "LinuxFileManager1.h"
#include "LinuxFileManager1Protocol.h"

#include "../controllers/SystemTrayController.h"
#include "../controllers/WorkspaceController.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFileInfo>
#include <QUrl>
#include <QWindow>

LinuxFileManager1::LinuxFileManager1(QObject *parent)
    : QObject(parent)
{
}

LinuxFileManager1::~LinuxFileManager1()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    if (m_objectRegistered) {
        bus.unregisterObject(QString::fromLatin1(LinuxFileManager1Protocol::FileManager1Path));
        m_objectRegistered = false;
    }
    if (m_registeredFileManager1Service) {
        bus.unregisterService(QString::fromLatin1(LinuxFileManager1Protocol::FileManager1Service));
        m_registeredFileManager1Service = false;
    }
    if (m_registeredInstanceService) {
        bus.unregisterService(QString::fromLatin1(LinuxFileManager1Protocol::FmInstanceService));
        m_registeredInstanceService = false;
    }
}

void LinuxFileManager1::attach(QWindow *window,
                               WorkspaceController *workspace,
                               SystemTrayController *systemTray)
{
    m_window = window;
    m_workspace = workspace;
    m_systemTray = systemTray;

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }

    if (!m_objectRegistered) {
        m_objectRegistered = bus.registerObject(
            QString::fromLatin1(LinuxFileManager1Protocol::FileManager1Path),
            this,
            QDBusConnection::ExportScriptableSlots);
    }

    if (!m_registeredInstanceService) {
        m_registeredInstanceService = bus.registerService(
            QString::fromLatin1(LinuxFileManager1Protocol::FmInstanceService));
    }

    if (!m_registeredFileManager1Service) {
        m_registeredFileManager1Service = bus.registerService(
            QString::fromLatin1(LinuxFileManager1Protocol::FileManager1Service));
    }
}

bool LinuxFileManager1::forwardToRunningInstance(const QStringList &paths)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface()) {
        return false;
    }

    const QString service = QString::fromLatin1(LinuxFileManager1Protocol::FmInstanceService);
    if (!bus.interface()->isServiceRegistered(service).value()) {
        return false;
    }

    QStringList uris;
    uris.reserve(paths.size());
    for (const QString &path : paths) {
        const QString trimmed = path.trimmed();
        if (!trimmed.isEmpty()) {
            uris.append(QUrl::fromLocalFile(trimmed).toString());
        }
    }

    QString method = QStringLiteral("ShowFolders");
    if (!paths.isEmpty() && !QFileInfo(paths.constFirst()).isDir()) {
        method = QStringLiteral("ShowItems");
    }

    QString startupId = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
    if (startupId.isEmpty()) {
        startupId = qEnvironmentVariable("DESKTOP_STARTUP_ID");
    }

    QDBusMessage message = QDBusMessage::createMethodCall(
        service,
        QString::fromLatin1(LinuxFileManager1Protocol::FileManager1Path),
        QString::fromLatin1(LinuxFileManager1Protocol::FileManager1Interface),
        method);
    message << uris << startupId;

    const QDBusMessage reply = bus.call(message, QDBus::Block, 3000);
    return reply.type() != QDBusMessage::ErrorMessage;
}

void LinuxFileManager1::ShowFolders(const QStringList &uriList, const QString &startUpId)
{
    const QStringList paths = LinuxFileManager1Protocol::localPathsFromUris(uriList);
    if (m_workspace && !paths.isEmpty()) {
        m_workspace->openExternalFolder(paths.constFirst());
    }
    activateMainWindow(startUpId);
}

void LinuxFileManager1::ShowItems(const QStringList &uriList, const QString &startUpId)
{
    const QStringList paths = LinuxFileManager1Protocol::localPathsFromUris(uriList);
    if (m_workspace && !paths.isEmpty()) {
        m_workspace->revealExternalItem(paths.constFirst());
    }
    activateMainWindow(startUpId);
}

void LinuxFileManager1::ShowItemProperties(const QStringList &uriList, const QString &startUpId)
{
    const QStringList paths = LinuxFileManager1Protocol::localPathsFromUris(uriList);
    if (m_workspace && !paths.isEmpty()) {
        m_workspace->showExternalItemProperties(paths);
    }
    activateMainWindow(startUpId);
}

void LinuxFileManager1::activateMainWindow(const QString &startUpId)
{
    const QString token = startUpId.trimmed();
    if (!token.isEmpty()) {
        qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
    }

    if (m_systemTray) {
        m_systemTray->showWindow();
        return;
    }

    if (!m_window) {
        return;
    }

    const Qt::WindowStates states = m_window->windowStates() & ~Qt::WindowMinimized;
    m_window->setWindowStates(states);
    if (states.testFlag(Qt::WindowFullScreen)) {
        m_window->showFullScreen();
    } else if (states.testFlag(Qt::WindowMaximized)) {
        m_window->showMaximized();
    } else {
        m_window->show();
    }
    m_window->raise();
    m_window->requestActivate();
}
