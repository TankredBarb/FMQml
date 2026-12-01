#pragma once

#include <QObject>
#include <QPointer>
#include <QStringList>

class QWindow;
class SystemTrayController;
class WorkspaceController;

class LinuxFileManager1 final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")

public:
    explicit LinuxFileManager1(QObject *parent = nullptr);
    ~LinuxFileManager1() override;

    void attach(QWindow *window, WorkspaceController *workspace, SystemTrayController *systemTray);

    static bool forwardToRunningInstance(const QStringList &paths);

public slots:
    Q_SCRIPTABLE void ShowFolders(const QStringList &uriList, const QString &startUpId);
    Q_SCRIPTABLE void ShowItems(const QStringList &uriList, const QString &startUpId);
    Q_SCRIPTABLE void ShowItemProperties(const QStringList &uriList, const QString &startUpId);

private:
    void activateMainWindow(const QString &startUpId = {});

    QPointer<QWindow> m_window;
    QPointer<WorkspaceController> m_workspace;
    QPointer<SystemTrayController> m_systemTray;
    bool m_objectRegistered = false;
    bool m_registeredInstanceService = false;
    bool m_registeredFileManager1Service = false;
};
