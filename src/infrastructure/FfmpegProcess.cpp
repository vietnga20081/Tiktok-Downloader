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

#include "infrastructure/FfmpegProcess.h"

#include <QMetaObject>
#include <QTimer>

FfmpegProcess::FfmpegProcess(QObject *parent)
    : IFfmpegRunner(parent)
{
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::SeparateChannels);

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
            this, &FfmpegProcess::handleReadyReadStdOut);
    connect(m_process, &QProcess::readyReadStandardError,
            this, &FfmpegProcess::handleReadyReadStdErr);
    connect(m_process, &QProcess::errorOccurred,
            this, &FfmpegProcess::handleProcessError);
    connect(m_process, &QProcess::finished,
            this, &FfmpegProcess::handleProcessFinished);
    connect(m_timeoutTimer, &QTimer::timeout,
            this, &FfmpegProcess::handleTimeout);
    connect(m_killEscalationTimer, &QTimer::timeout,
            this, &FfmpegProcess::forceKillProcessTree);
}

FfmpegProcess::~FfmpegProcess()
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

void FfmpegProcess::start(const ProcessRunSpec &spec)
{
    if (m_active) {
        cancel();
    }

    m_stdOutBuffer.clear();
    m_stdErrBuffer.clear();
    m_lastErrorString.clear();
    m_startedPid = 0;

    m_active = true;
    m_startedSignaled = false;
    m_timedOut = false;
    m_cancelled = false;
    m_resultEmitted = false;

    if (spec.executable.trimmed().isEmpty()) {
        m_active = false;
        m_resultEmitted = true;
        ProcessRunResult invalid;
        invalid.errorString = QStringLiteral("Đường dẫn thực thi FFmpeg đang trống.");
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

void FfmpegProcess::cancel()
{
    if (!m_active) {
        return;
    }
    requestStop(false);
}

bool FfmpegProcess::isRunning() const
{
    return m_active;
}

void FfmpegProcess::handleReadyReadStdOut()
{
    const QByteArray chunk = m_process->readAllStandardOutput();
    const qsizetype remaining = kMaxBufferBytes - m_stdOutBuffer.size();
    if (remaining > 0 && !chunk.isEmpty()) {
        m_stdOutBuffer.append(chunk.constData(), qMin(remaining, chunk.size()));
    }
}

void FfmpegProcess::handleReadyReadStdErr()
{
    const QByteArray chunk = m_process->readAllStandardError();
    const qsizetype remaining = kMaxBufferBytes - m_stdErrBuffer.size();
    if (remaining > 0 && !chunk.isEmpty()) {
        m_stdErrBuffer.append(chunk.constData(), qMin(remaining, chunk.size()));
    }
}

void FfmpegProcess::handleProcessError(QProcess::ProcessError error)
{
    m_lastErrorString = m_process->errorString();
    if (error == QProcess::FailedToStart && m_active && !m_resultEmitted) {
        QMetaObject::invokeMethod(this, [this] {
            emitFinalResultIfNeeded(-1, QProcess::CrashExit);
        }, Qt::QueuedConnection);
    }
}

void FfmpegProcess::handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    handleReadyReadStdOut();
    handleReadyReadStdErr();
    emitFinalResultIfNeeded(exitCode, exitStatus);
}

void FfmpegProcess::handleTimeout()
{
    if (!m_active) {
        return;
    }
    requestStop(true);
}

void FfmpegProcess::requestStop(bool isTimeout)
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
        m_killEscalationTimer->start(800);
    }
}

void FfmpegProcess::forceKillProcessTree()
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

void FfmpegProcess::emitFinalResultIfNeeded(int exitCode, QProcess::ExitStatus exitStatus)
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
    res.exitCode = (exitStatus == QProcess::NormalExit) ? exitCode : -1;
    res.stdOut = m_stdOutBuffer;
    res.stdErr = m_stdErrBuffer;
    res.errorString = m_lastErrorString;

    emit finished(res);
}

// ============================================================================
// FakeFfmpegRunner
// ============================================================================

FakeFfmpegRunner::FakeFfmpegRunner(QObject *parent)
    : IFfmpegRunner(parent)
{
    m_delayTimer = new QTimer(this);
    m_delayTimer->setSingleShot(true);
    connect(m_delayTimer, &QTimer::timeout, this, [this] {
        if (!m_running) {
            return;
        }
        m_running = false;
        emit finished(m_pendingResult);
    });
}

void FakeFfmpegRunner::setHandler(Handler handler)
{
    m_handler = std::move(handler);
}

void FakeFfmpegRunner::enqueueResult(const ProcessRunResult &result)
{
    m_queue.append(result);
}

void FakeFfmpegRunner::setSimulatedDelayMs(int delayMs)
{
    m_simulatedDelayMs = qMax(0, delayMs);
}

const QList<ProcessRunSpec> &FakeFfmpegRunner::recordedSpecs() const
{
    return m_recordedSpecs;
}

void FakeFfmpegRunner::clearRecordedSpecs()
{
    m_recordedSpecs.clear();
}

void FakeFfmpegRunner::start(const ProcessRunSpec &spec)
{
    m_recordedSpecs.append(spec);
    m_running = true;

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
        m_delayTimer->start(m_simulatedDelayMs);
    } else {
        QMetaObject::invokeMethod(this, [this] {
            if (!m_running) {
                return;
            }
            m_running = false;
            emit finished(m_pendingResult);
        }, Qt::QueuedConnection);
    }
}

void FakeFfmpegRunner::cancel()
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

bool FakeFfmpegRunner::isRunning() const
{
    return m_running;
}
