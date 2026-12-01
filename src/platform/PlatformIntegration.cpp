#include "PlatformIntegration.h"

#include "../app/AppServices.h"

PlatformIntegration::PlatformIntegration(QObject *parent)
    : QObject(parent)
{
}

void PlatformIntegration::attach(QWindow *window, AppServices *services)
{
#if defined(Q_OS_WIN) || (defined(Q_OS_UNIX) && !defined(Q_OS_DARWIN))
    if (!services) {
        return;
    }
    m_taskbarProgress.attachWindow(window);
    m_taskbarProgress.setOperationQueue(services->workspace()->operationQueue());
    m_taskbarProgress.setIsoMountManager(services->workspace()->isoMountManager());
#endif
#if defined(Q_OS_UNIX) && !defined(Q_OS_DARWIN)
    m_sleepInhibitor.setOperationQueue(services->workspace()->operationQueue());
    m_fileManager1.attach(window, services->workspace(), services->systemTray());
#endif
#if !defined(Q_OS_WIN) && !(defined(Q_OS_UNIX) && !defined(Q_OS_DARWIN))
    Q_UNUSED(window);
    Q_UNUSED(services);
#endif
}
