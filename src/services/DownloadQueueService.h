#pragma once

#include "core/DownloadOptions.h"
#include "core/DownloadTask.h"
#include "infrastructure/FfmpegProcess.h"
#include "infrastructure/RuntimeLocator.h"
#include "infrastructure/YtDlpProcess.h"
#include "services/AudioProcessingService.h"

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class QTimer;

struct QueueAggregateProgress {
    double overallPercent{0.0};
    double currentSpeedBytesPerSec{0.0};
    int currentEtaSeconds{-1};
    qint64 elapsedSeconds{0};
    int totalTasks{0};
    int completedTasks{0};
    int failedTasks{0};
    int stoppedTasks{0};
};

class DownloadQueueService final : public QObject
{
    Q_OBJECT
public:
    enum class QueueStatus {
        Idle,
        Running,
        Pausing,
        Paused,
        Stopping,
        Stopped,
        Completed
    };

    explicit DownloadQueueService(IYtDlpRunner *customRunner = nullptr,
                                  QObject *parent = nullptr);

    explicit DownloadQueueService(IYtDlpRunner *customRunner,
                                  IFfmpegRunner *customFfmpegRunner,
                                  QObject *parent = nullptr);

    RuntimeLocator &runtimeLocator();
    const RuntimeLocator &runtimeLocator() const;

    QueueStatus status() const;
    bool isActive() const;
    const QList<DownloadTask> &tasks() const;
    QueueAggregateProgress aggregateProgress() const;

    bool startQueue(const QList<DownloadTask> &selectedTasks,
                    const DownloadOptions &options);
    void pause();
    void resume();
    void stop();

    static QStringList buildDownloadArgs(const DownloadTask &task,
                                         const DownloadOptions &options);

signals:
    void queueStatusChanged(DownloadQueueService::QueueStatus status,
                            const QString &statusMessage);
    void taskUpdated(int rowIndex, const DownloadTask &task);
    void aggregateProgressChanged(const QueueAggregateProgress &summary);
    void logMessage(const QString &message, bool isWarning, bool isError);
    void queueFinished(const QueueAggregateProgress &finalSummary);

private slots:
    void onStdOutLine(const QString &line);
    void onStdErrLine(const QString &line);
    void onRunnerFinished(const ProcessRunResult &result);
    void onAudioProcessingFinished(const AudioProcessResult &audioResult);
    void onElapsedTick();

private:
    void initConnections();
    void setQueueStatus(QueueStatus nextStatus, const QString &message);
    void dispatchNextTask();
    bool transitionTaskState(int taskIdx, DownloadState nextState);
    qint64 currentElapsedSeconds() const;
    void emitAggregateUpdate();
    void finishQueueRun(QueueStatus terminalStatus, const QString &message);
    static QString classifyDownloadError(const QString &stdErrText,
                                         CookieBrowser cookieBrowser,
                                         int exitCode);

    RuntimeLocator m_locator;
    IYtDlpRunner *m_runner{};
    AudioProcessingService *m_audioService{};
    QTimer *m_elapsedTimer{};
    QElapsedTimer m_activeSegmentClock;

    QueueStatus m_status{QueueStatus::Idle};
    DownloadOptions m_options;
    QList<DownloadTask> m_tasks;
    int m_activeIndex{-1};
    QString m_activeBinaryPath;
    QStringList m_recentStdErrLines;
    qint64 m_accumulatedElapsedMs{0};
    bool m_activeArchiveSkipped{false};
    bool m_pauseAfterAudioStep{false};
};
