#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <functional>

class QTimer;

struct ProcessRunSpec {
    QString executable;
    QStringList arguments;
    int timeoutMs{60000};
};

struct ProcessRunResult {
    bool started{false};
    bool timedOut{false};
    bool cancelled{false};
    bool outputTruncated{false};
    int exitCode{-1};
    QByteArray stdOut;
    QByteArray stdErr;
    QString errorString;
    QStringList simulatedStdOutLines;
    QStringList simulatedStdErrLines;
};

class IYtDlpRunner : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~IYtDlpRunner() override = default;

    virtual void start(const ProcessRunSpec &spec) = 0;
    virtual void cancel() = 0;
    virtual bool isRunning() const = 0;

signals:
    void stdOutLine(const QString &line);
    void stdErrLine(const QString &line);
    void finished(const ProcessRunResult &result);
};

class YtDlpProcess final : public IYtDlpRunner
{
    Q_OBJECT
public:
    static constexpr qsizetype kMaxStdOutBytes = 32 * 1024 * 1024; // 32 MB
    static constexpr qsizetype kMaxStdErrBytes = 512 * 1024;       // 512 KB
    static constexpr qsizetype kMaxLineBufferBytes = 64 * 1024;    // 64 KB per line

    explicit YtDlpProcess(QObject *parent = nullptr);
    ~YtDlpProcess() override;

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
    void feedLineBuffer(const QByteArray &chunk, QByteArray &remainder, bool isStdErr);
    void flushLineBuffer(QByteArray &remainder, bool isStdErr);
    void requestStop(bool isTimeout);
    void forceKillProcessTree();
    void emitFinalResultIfNeeded(int exitCode, QProcess::ExitStatus exitStatus);

    QProcess *m_process{};
    QTimer *m_timeoutTimer{};
    QTimer *m_killEscalationTimer{};

    QByteArray m_stdOutBuffer;
    QByteArray m_stdErrBuffer;
    QByteArray m_stdOutLineRemainder;
    QByteArray m_stdErrLineRemainder;
    QString m_lastErrorString;
    qint64 m_startedPid{0};

    bool m_active{false};
    bool m_startedSignaled{false};
    bool m_timedOut{false};
    bool m_cancelled{false};
    bool m_outputTruncated{false};
    bool m_resultEmitted{false};
};

class FakeYtDlpRunner final : public IYtDlpRunner
{
    Q_OBJECT
public:
    using Handler = std::function<ProcessRunResult(const ProcessRunSpec &)>;

    explicit FakeYtDlpRunner(QObject *parent = nullptr);

    void setHandler(Handler handler);
    void enqueueResult(const ProcessRunResult &result);
    void setSimulatedDelayMs(int delayMs);

    const QList<ProcessRunSpec> &recordedSpecs() const;
    void clearRecordedSpecs();

    void start(const ProcessRunSpec &spec) override;
    void cancel() override;
    bool isRunning() const override;

private:
    void emitPendingLines();

    Handler m_handler;
    QList<ProcessRunResult> m_queue;
    QList<ProcessRunSpec> m_recordedSpecs;
    QTimer *m_delayTimer{};
    ProcessRunResult m_pendingResult;
    int m_simulatedDelayMs{0};
    bool m_running{false};
    bool m_linesEmittedForCurrentRun{false};
};
