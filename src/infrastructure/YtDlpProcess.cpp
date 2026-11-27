#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif

#include "infrastructure/YtDlpProcess.h"

#include <QMetaObject>
#include <QProcessEnvironment>
#include <QTimer>

YtDlpProcess::YtDlpProcess(QObject *parent)
    : IYtDlpRunner(parent)
{
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::SeparateChannels);

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    env.insert(QStringLiteral("PYTHONUTF8"), QStringLiteral("1"));
    m_process->setProcessEnvironment(env);

#ifdef _WIN32
    m_process->setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments *args) {
            args->flags |= CREATE_NO_WINDOW;
        });
#else
    m_process->setChildProcessModifier([] {
        ::setpgid(0, 0);
    });
#endif

    m_timeoutTimer = new QTimer(this);
    m_timeoutTimer->setSingleShot(true);

    m_killEscalationTimer = new QTimer(this);
    m_killEscalationTimer->setSingleShot(true);

    connect(m_process, &QProcess::started, this, [this] {
        m_startedSignaled = true;
        m_startedPid = m_process->processId();
    });
    connect(m_process, &QProcess::readyReadStandardOutput,
            this, &YtDlpProcess::handleReadyReadStdOut);
    connect(m_process, &QProcess::readyReadStandardError,
            this, &YtDlpProcess::handleReadyReadStdErr);
    connect(m_process, &QProcess::errorOccurred,
            this, &YtDlpProcess::handleProcessError);
    connect(m_process, &QProcess::finished,
            this, &YtDlpProcess::handleProcessFinished);
    connect(m_timeoutTimer, &QTimer::timeout,
            this, &YtDlpProcess::handleTimeout);
    connect(m_killEscalationTimer, &QTimer::timeout,
            this, &YtDlpProcess::forceKillProcessTree);
}

YtDlpProcess::~YtDlpProcess()
{
    m_timeoutTimer->stop();
    m_killEscalationTimer->stop();
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->disconnect(this);
        const qint64 pid = m_startedPid > 0 ? m_startedPid : m_process->processId();
#ifdef _WIN32
        if (pid > 0) {
            QProcess killer;
            killer.setCreateProcessArgumentsModifier(
                [](QProcess::CreateProcessArguments *args) {
                    args->flags |= CREATE_NO_WINDOW;
                });
            killer.setStandardOutputFile(QProcess::nullDevice());
            killer.setStandardErrorFile(QProcess::nullDevice());
            killer.start(QStringLiteral("taskkill"),
                         {QStringLiteral("/PID"), QString::number(pid),
                          QStringLiteral("/T"), QStringLiteral("/F")});
            killer.waitForFinished(800);
        }
#else
        if (pid > 0) {
            ::kill(-static_cast<pid_t>(pid), SIGKILL);
        }
#endif
        m_process->kill();
        m_process->waitForFinished(800);
    }
}

void YtDlpProcess::start(const ProcessRunSpec &spec)
{
    if (m_active) {
        cancel();
    }

    m_stdOutBuffer.clear();
    m_stdErrBuffer.clear();
    m_stdOutLineRemainder.clear();
    m_stdErrLineRemainder.clear();
    m_lastErrorString.clear();
    m_startedPid = 0;

    m_active = true;
    m_startedSignaled = false;
    m_timedOut = false;
    m_cancelled = false;
    m_outputTruncated = false;
    m_resultEmitted = false;

    if (spec.executable.trimmed().isEmpty()) {
        m_active = false;
        m_resultEmitted = true;
        ProcessRunResult invalid;
        invalid.errorString = QStringLiteral("Đường dẫn thực thi yt-dlp đang trống.");
        QMetaObject::invokeMethod(this, [this, invalid] {
            emit finished(invalid);
        }, Qt::QueuedConnection);
        return;
    }

    if (spec.timeoutMs > 0) {
        m_timeoutTimer->start(spec.timeoutMs);
    }

    m_process->start(spec.executable, spec.arguments, QIODevice::ReadOnly);
}

void YtDlpProcess::cancel()
{
    if (!m_active) {
        return;
    }
    requestStop(false);
}

bool YtDlpProcess::isRunning() const
{
    return m_active;
}

void YtDlpProcess::feedLineBuffer(const QByteArray &chunk, QByteArray &remainder, bool isStdErr)
{
    for (char ch : chunk) {
        if (ch == '\n' || ch == '\r') {
            if (!remainder.isEmpty()) {
                const QString line = QString::fromUtf8(remainder);
                remainder.clear();
                if (isStdErr) {
                    emit stdErrLine(line);
                } else {
                    emit stdOutLine(line);
                }
            }
        } else {
            if (remainder.size() < kMaxLineBufferBytes) {
                remainder.append(ch);
            }
        }
    }
}

void YtDlpProcess::flushLineBuffer(QByteArray &remainder, bool isStdErr)
{
    if (remainder.isEmpty()) {
        return;
    }
    const QString line = QString::fromUtf8(remainder);
    remainder.clear();
    if (isStdErr) {
        emit stdErrLine(line);
    } else {
        emit stdOutLine(line);
    }
}

void YtDlpProcess::handleReadyReadStdOut()
{
    const QByteArray chunk = m_process->readAllStandardOutput();
    if (chunk.isEmpty()) {
        return;
    }

    const qsizetype remaining = kMaxStdOutBytes - m_stdOutBuffer.size();
    if (remaining <= 0) {
        m_outputTruncated = true;
    } else if (chunk.size() > remaining) {
        m_stdOutBuffer.append(chunk.constData(), remaining);
        m_outputTruncated = true;
    } else {
        m_stdOutBuffer.append(chunk);
    }

    feedLineBuffer(chunk, m_stdOutLineRemainder, false);
}

void YtDlpProcess::handleReadyReadStdErr()
{
    const QByteArray chunk = m_process->readAllStandardError();
    if (chunk.isEmpty()) {
        return;
    }

    const qsizetype remaining = kMaxStdErrBytes - m_stdErrBuffer.size();
    if (remaining > 0) {
        if (chunk.size() > remaining) {
            m_stdErrBuffer.append(chunk.constData(), remaining);
        } else {
            m_stdErrBuffer.append(chunk);
        }
    }

    feedLineBuffer(chunk, m_stdErrLineRemainder, true);
}

void YtDlpProcess::handleProcessError(QProcess::ProcessError error)
{
    m_lastErrorString = m_process->errorString();
    if (error == QProcess::FailedToStart && m_active && !m_resultEmitted) {
        QMetaObject::invokeMethod(this, [this] {
            emitFinalResultIfNeeded(-1, QProcess::CrashExit);
        }, Qt::QueuedConnection);
    }
}

void YtDlpProcess::handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    handleReadyReadStdOut();
    handleReadyReadStdErr();
    flushLineBuffer(m_stdOutLineRemainder, false);
    flushLineBuffer(m_stdErrLineRemainder, true);
    emitFinalResultIfNeeded(exitCode, exitStatus);
}

void YtDlpProcess::handleTimeout()
{
    if (!m_active) {
        return;
    }
    requestStop(true);
}

void YtDlpProcess::requestStop(bool isTimeout)
{
    if (isTimeout) {
        m_timedOut = true;
    } else {
        m_cancelled = true;
    }
    m_timeoutTimer->stop();

    if (m_process->state() == QProcess::NotRunning) {
        emitFinalResultIfNeeded(-1, QProcess::CrashExit);
        return;
    }

#ifndef _WIN32
    const qint64 pgid = m_startedPid > 0 ? m_startedPid : m_process->processId();
    if (pgid > 0) {
        ::kill(-static_cast<pid_t>(pgid), SIGTERM);
    }
#endif
    m_process->terminate();
    if (!m_killEscalationTimer->isActive()) {
        m_killEscalationTimer->start(900);
    }
}

void YtDlpProcess::forceKillProcessTree()
{
    const qint64 pid = m_startedPid > 0 ? m_startedPid : m_process->processId();
#ifdef _WIN32
    if (pid > 0) {
        auto *killer = new QProcess();
        killer->setCreateProcessArgumentsModifier(
            [](QProcess::CreateProcessArguments *args) {
                args->flags |= CREATE_NO_WINDOW;
            });
        killer->setStandardOutputFile(QProcess::nullDevice());
        killer->setStandardErrorFile(QProcess::nullDevice());
        QObject::connect(killer, &QProcess::finished, killer, &QObject::deleteLater);
        QObject::connect(killer, &QProcess::errorOccurred, killer, &QObject::deleteLater);
        killer->start(
            QStringLiteral("taskkill"),
            {QStringLiteral("/PID"), QString::number(pid),
             QStringLiteral("/T"), QStringLiteral("/F")});
    }
#else
    if (pid > 0) {
        ::kill(-static_cast<pid_t>(pid), SIGKILL);
    }
#endif
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
    }
}

void YtDlpProcess::emitFinalResultIfNeeded(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (m_resultEmitted) {
        return;
    }
    m_resultEmitted = true;
    m_active = false;
    m_timeoutTimer->stop();
    m_killEscalationTimer->stop();

    ProcessRunResult res;
    res.started = m_startedSignaled;
    res.timedOut = m_timedOut;
    res.cancelled = m_cancelled;
    res.outputTruncated = m_outputTruncated;
    res.exitCode = (exitStatus == QProcess::NormalExit) ? exitCode : -1;
    res.stdOut = m_stdOutBuffer;
    res.stdErr = m_stdErrBuffer;
    res.errorString = m_lastErrorString;

    emit finished(res);
}

// ============================================================================
// FakeYtDlpRunner
// ============================================================================

FakeYtDlpRunner::FakeYtDlpRunner(QObject *parent)
    : IYtDlpRunner(parent)
{
    m_delayTimer = new QTimer(this);
    m_delayTimer->setSingleShot(true);
    connect(m_delayTimer, &QTimer::timeout, this, [this] {
        if (!m_running) {
            return;
        }
        emitPendingLines();
        m_running = false;
        emit finished(m_pendingResult);
    });
}

void FakeYtDlpRunner::setHandler(Handler handler)
{
    m_handler = std::move(handler);
}

void FakeYtDlpRunner::enqueueResult(const ProcessRunResult &result)
{
    m_queue.append(result);
}

void FakeYtDlpRunner::setSimulatedDelayMs(int delayMs)
{
    m_simulatedDelayMs = qMax(0, delayMs);
}

const QList<ProcessRunSpec> &FakeYtDlpRunner::recordedSpecs() const
{
    return m_recordedSpecs;
}

void FakeYtDlpRunner::clearRecordedSpecs()
{
    m_recordedSpecs.clear();
}

void FakeYtDlpRunner::emitPendingLines()
{
    if (m_linesEmittedForCurrentRun) {
        return;
    }
    m_linesEmittedForCurrentRun = true;

    for (const QString &line : m_pendingResult.simulatedStdOutLines) {
        emit stdOutLine(line);
    }
    for (const QString &errLine : m_pendingResult.simulatedStdErrLines) {
        emit stdErrLine(errLine);
    }
}

void FakeYtDlpRunner::start(const ProcessRunSpec &spec)
{
    m_recordedSpecs.append(spec);
    m_running = true;
    m_linesEmittedForCurrentRun = false;

    if (!m_queue.isEmpty()) {
        m_pendingResult = m_queue.takeFirst();
    } else if (m_handler) {
        m_pendingResult = m_handler(spec);
    } else {
        m_pendingResult = ProcessRunResult{};
        m_pendingResult.started = true;
        m_pendingResult.exitCode = 0;
    }

    if (m_simulatedDelayMs > 0) {
        // Emit streaming lines right away while process stays active during delay
        QMetaObject::invokeMethod(this, [this] {
            if (m_running) {
                emitPendingLines();
            }
        }, Qt::QueuedConnection);
        m_delayTimer->start(m_simulatedDelayMs);
    } else {
        QMetaObject::invokeMethod(this, [this] {
            if (!m_running) {
                return;
            }
            emitPendingLines();
            m_running = false;
            emit finished(m_pendingResult);
        }, Qt::QueuedConnection);
    }
}

void FakeYtDlpRunner::cancel()
{
    if (!m_running) {
        return;
    }
    m_delayTimer->stop();
    m_running = false;

    ProcessRunResult cancelledResult;
    cancelledResult.started = true;
    cancelledResult.cancelled = true;
    cancelledResult.exitCode = -1;
    QMetaObject::invokeMethod(this, [this, cancelledResult] {
        emit finished(cancelledResult);
    }, Qt::QueuedConnection);
}

bool FakeYtDlpRunner::isRunning() const
{
    return m_running;
}
