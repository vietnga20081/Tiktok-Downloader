#pragma once

#include "infrastructure/YtDlpProcess.h"

#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <functional>

class QTimer;

class IFfmpegRunner : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~IFfmpegRunner() override = default;

    virtual void start(const ProcessRunSpec &spec) = 0;
    virtual void cancel() = 0;
    virtual bool isRunning() const = 0;

signals:
    void finished(const ProcessRunResult &result);
};

class FfmpegProcess final : public IFfmpegRunner
{
    Q_OBJECT
public:
    static constexpr qsizetype kMaxBufferBytes = 1024 * 1024; // 1 MB

    explicit FfmpegProcess(QObject *parent = nullptr);
    ~FfmpegProcess() override;

    void start(const ProcessRunSpec &spec) override;
    void cancel() override;
    bool isRunning() const override;

private slots:
    void handleReadyReadStdOut();
    void handleReadyReadStdErr();
    void handleProcessError(QProcess::ProcessError error);
    void handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void handleTimeout();

private:
    void requestStop(bool isTimeout);
    void forceKillProcessTree();
    void emitFinalResultIfNeeded(int exitCode, QProcess::ExitStatus exitStatus);

    QProcess *m_process{};
    QTimer *m_timeoutTimer{};
    QTimer *m_killEscalationTimer{};

    QByteArray m_stdOutBuffer;
    QByteArray m_stdErrBuffer;
    QString m_lastErrorString;
    qint64 m_startedPid{0};

    bool m_active{false};
    bool m_startedSignaled{false};
    bool m_timedOut{false};
    bool m_cancelled{false};
    bool m_resultEmitted{false};
};

class FakeFfmpegRunner final : public IFfmpegRunner
{
    Q_OBJECT
public:
    using Handler = std::function<ProcessRunResult(const ProcessRunSpec &)>;

    explicit FakeFfmpegRunner(QObject *parent = nullptr);

    void setHandler(Handler handler);
    void enqueueResult(const ProcessRunResult &result);
    void setSimulatedDelayMs(int delayMs);

    const QList<ProcessRunSpec> &recordedSpecs() const;
    void clearRecordedSpecs();

    void start(const ProcessRunSpec &spec) override;
    void cancel() override;
    bool isRunning() const override;

private:
    Handler m_handler;
    QList<ProcessRunResult> m_queue;
    QList<ProcessRunSpec> m_recordedSpecs;
    QTimer *m_delayTimer{};
    ProcessRunResult m_pendingResult;
    int m_simulatedDelayMs{0};
    bool m_running{false};
};
