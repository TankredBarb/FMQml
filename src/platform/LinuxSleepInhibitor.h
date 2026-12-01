#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

class OperationQueue;

class LinuxSleepInhibitor final : public QObject {
    Q_OBJECT

public:
    explicit LinuxSleepInhibitor(QObject *parent = nullptr);
    ~LinuxSleepInhibitor() override;

    void setOperationQueue(OperationQueue *queue);

private:
    void syncInhibitState();
    void acquireInhibit();
    void acquirePowerManagementInhibit(quint64 generation);
    void releaseInhibit();
    void closePortalRequest(const QString &objectPath) const;
    void unInhibitPowerManagement(quint32 cookie) const;

    QPointer<OperationQueue> m_queue;
    QTimer m_delayTimer;
    quint64 m_generation = 0;
    bool m_requested = false;
    QString m_portalRequestPath;
    quint32 m_pmCookie = 0;
    bool m_hasPmCookie = false;
};
