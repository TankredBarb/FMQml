#pragma once

#include <QList>
#include <QString>
#include <QStringList>

struct ServiceMenuAction {
    QString id;
    QString text;
    QString iconName;
    QString submenu;
    QString desktopFilePath;
    QString exec;
};

struct ServiceMenuLaunchResult {
    bool ok = false;
    QString errorMessage;
};

class LinuxServiceMenuBackend {
public:
    static QStringList defaultSearchDirectories();
    static QList<ServiceMenuAction> actionsForPaths(const QStringList &paths,
                                                    const QStringList &searchDirectories = {});
    static QList<QStringList> expandExecCommands(const ServiceMenuAction &action,
                                                 const QStringList &paths);
    static ServiceMenuLaunchResult triggerAction(const QStringList &paths,
                                                 const QString &actionId,
                                                 const QStringList &searchDirectories = {});
};
