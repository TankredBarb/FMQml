#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVariantMap>

class IsoMountManager;
class OperationQueue;
class QEvent;
class QWindow;

class LinuxTaskbarProgress final : public QObject {
    Q_OBJECT

public:
    explicit LinuxTaskbarProgress(QObject *parent = nullptr);
    ~LinuxTaskbarProgress() override;

    void attachWindow(QWindow *window);
    void setOperationQueue(OperationQueue *queue);
    void setIsoMountManager(IsoMountManager *manager);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onKdeJobCancelRequested();
    void onKdeJobUpdateRequested();

private:
    enum class State {
        NoProgress,
        Indeterminate,
        Normal,
        Error
    };

    enum class JobSource {
        None,
        OperationQueue,
        Iso
    };

    void refresh();
    void setNoProgress();
    void setIndeterminate();
    void setNormalProgress(double progress);
    void setError();
    void sendProgress(bool visible, double progress, bool urgent);

    bool shouldShowKdeJobViewNow() const;
    void syncKdeJobView();
    void startKdeJobViewIfNeeded();
    void setActiveJob(JobSource source, const QString &title, const QString &destination, bool cancelable);
    void finishActiveJob(JobSource source, bool aborted, const QString &errorMessage);

    void beginKdeJobView(bool immediate);
    void updateKdeJobView(bool forceFull);
    void endKdeJobView(bool aborted, const QString &errorMessage);
    void dismissKdeJobViewSilently();
    void terminateKdeJobView(quint32 errorCode, const QString &errorMessage, const QVariantMap &hints);
    void disconnectKdeJobSignals(const QString &objectPath);
    void sendKdeJobTerminate(const QString &objectPath,
                             quint32 errorCode,
                             const QString &errorMessage,
                             const QVariantMap &hints);

    QPointer<QWindow> m_window;
    OperationQueue *m_queue = nullptr;
    IsoMountManager *m_isoMountManager = nullptr;
    bool m_isoActivity = false;
    bool m_isoError = false;
    QTimer m_isoErrorResetTimer;

    State m_state = State::NoProgress;
    double m_progress = -1.0;
    bool m_urgent = false;

    JobSource m_activeSource = JobSource::None;
    QString m_activeTitle;
    QString m_activeDestination;
    bool m_activeCancelable = false;

    bool m_kdeJobRequested = false;
    quint64 m_kdeJobGeneration = 0;
    QString m_kdeJobObjectPath;
    QTimer m_kdeJobShowTimer;

    quint64 m_pendingTerminateGeneration = 0;
    quint32 m_pendingTerminateErrorCode = 0;
    QString m_pendingTerminateErrorMessage;
    QVariantMap m_pendingTerminateHints;

    int m_lastKdeJobPercent = -2;
    QString m_lastKdeJobInfo;
    int m_lastKdeJobCompletedItems = -1;
    int m_lastKdeJobTotalItems = -1;
    double m_lastKdeJobSpeed = -1.0;
    QElapsedTimer m_kdeJobSpeedTimer;
};
