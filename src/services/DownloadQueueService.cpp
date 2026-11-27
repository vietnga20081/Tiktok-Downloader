#include "services/DownloadQueueService.h"
#include "infrastructure/ArchiveRepository.h"
#include "infrastructure/FileSystem.h"
#include "infrastructure/JsonParser.h"
#include "infrastructure/ProgressParser.h"

#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QTimer>
#include <QtGlobal>

DownloadQueueService::DownloadQueueService(IYtDlpRunner *customRunner, QObject *parent)
    : QObject(parent)
    , m_runner(customRunner)
{
    if (!m_runner) {
        m_runner = new YtDlpProcess(this);
    }
    m_audioService = new AudioProcessingService(nullptr, this);
    initConnections();
}

DownloadQueueService::DownloadQueueService(IYtDlpRunner *customRunner,
                                           IFfmpegRunner *customFfmpegRunner,
                                           QObject *parent)
    : QObject(parent)
    , m_runner(customRunner)
{
    if (!m_runner) {
        m_runner = new YtDlpProcess(this);
    }
    m_audioService = new AudioProcessingService(customFfmpegRunner, this);
    initConnections();
}

void DownloadQueueService::initConnections()
{
    m_elapsedTimer = new QTimer(this);
    m_elapsedTimer->setInterval(1000);

    connect(m_runner, &IYtDlpRunner::stdOutLine,
            this, &DownloadQueueService::onStdOutLine);
    connect(m_runner, &IYtDlpRunner::stdErrLine,
            this, &DownloadQueueService::onStdErrLine);
    connect(m_runner, &IYtDlpRunner::finished,
            this, &DownloadQueueService::onRunnerFinished);
    connect(m_audioService, &AudioProcessingService::finished,
            this, &DownloadQueueService::onAudioProcessingFinished);
    connect(m_elapsedTimer, &QTimer::timeout,
            this, &DownloadQueueService::onElapsedTick);
}

RuntimeLocator &DownloadQueueService::runtimeLocator()
{
    return m_locator;
}

const RuntimeLocator &DownloadQueueService::runtimeLocator() const
{
    return m_locator;
}

DownloadQueueService::QueueStatus DownloadQueueService::status() const
{
    return m_status;
}

bool DownloadQueueService::isActive() const
{
    return m_status == QueueStatus::Running
           || m_status == QueueStatus::Pausing
           || m_status == QueueStatus::Paused
           || m_status == QueueStatus::Stopping;
}

const QList<DownloadTask> &DownloadQueueService::tasks() const
{
    return m_tasks;
}

QStringList DownloadQueueService::buildDownloadArgs(const DownloadTask &task,
                                                    const DownloadOptions &options)
{
    const QString fmt = options.formatSelector.trimmed().isEmpty()
        ? QStringLiteral("mp4/best")
        : options.formatSelector.trimmed();

    QStringList args{
        QStringLiteral("--encoding"), QStringLiteral("utf-8"),
        QStringLiteral("--no-color"),
        QStringLiteral("--newline"),
        QStringLiteral("--continue"),
        QStringLiteral("--no-playlist"),
        QStringLiteral("--windows-filenames"),
        QStringLiteral("--socket-timeout"), QStringLiteral("25"),
        QStringLiteral("-f"), fmt,
        QStringLiteral("-o"), task.outputTemplate
    };

    if (options.archiveEnabled && !options.outputRoot.trimmed().isEmpty()) {
        args << QStringLiteral("--download-archive")
             << QDir::toNativeSeparators(
                    ArchiveRepository::resolveWritableArchivePath(options.outputRoot, task.targetDirectory));
    }

    const QString cookieArg = cookieBrowserToCliName(options.cookieBrowser);
    if (!cookieArg.isEmpty()) {
        args << QStringLiteral("--cookies-from-browser") << cookieArg;
    }

    args << QStringLiteral("--") << task.video.webpageUrl;
    return args;
}

bool DownloadQueueService::startQueue(const QList<DownloadTask> &selectedTasks,
                                      const DownloadOptions &options)
{
    if (isActive()) {
        return false;
    }
    if (selectedTasks.isEmpty()) {
        return false;
    }

    QString dirErr;
    if (!FileSystem::ensureDirectoryExists(options.outputRoot, &dirErr)) {
        emit logMessage(dirErr, false, true);
        return false;
    }

    const BinaryLocation loc = m_locator.locateYtDlp();
    if (!loc.found) {
        emit logMessage(
            QStringLiteral("Không tìm thấy yt-dlp.exe. Hãy đặt yt-dlp.exe cạnh ứng dụng hoặc thêm vào PATH hệ thống."),
            false,
            true);
        return false;
    }

    m_audioService->runtimeLocator().setFfmpegOverride(m_locator.ffmpegOverride());
    m_activeBinaryPath = loc.executablePath;
    m_options = options;
    m_tasks = selectedTasks;
    m_activeIndex = -1;
    m_recentStdErrLines.clear();
    m_accumulatedElapsedMs = 0;
    m_activeArchiveSkipped = false;
    m_pauseAfterAudioStep = false;

    for (auto &task : m_tasks) {
        if (task.state == DownloadState::Failed || task.state == DownloadState::Stopped) {
            DownloadStateMachine::transition(task.state, DownloadState::Queued);
        } else {
            task.state = DownloadState::Queued;
        }
        task.progress = ProgressInfo{};
        task.capturedDestinationPath.clear();
        task.finalOutputPath.clear();
        task.errorMessage.clear();
        task.technicalDetail.clear();
        task.skippedByArchive = false;
        emit taskUpdated(task.rowIndex, task);
    }

    m_activeSegmentClock.start();
    m_elapsedTimer->start();

    setQueueStatus(QueueStatus::Running,
                   QString("Đang tải hàng đợi (%1 video)…").arg(m_tasks.size()));
    emitAggregateUpdate();

    QMetaObject::invokeMethod(this, &DownloadQueueService::dispatchNextTask, Qt::QueuedConnection);
    return true;
}

void DownloadQueueService::pause()
{
    if (m_status != QueueStatus::Running) {
        return;
    }

    // If currently in short FFmpeg post-processing step, let it finish cleanly then pause before next video
    if (m_audioService && m_audioService->isBusy()) {
        m_pauseAfterAudioStep = true;
        setQueueStatus(QueueStatus::Pausing,
                       QStringLiteral("Đang hoàn tất bước trộn âm thanh hiện tại trước khi tạm dừng…"));
        return;
    }

    if (m_activeSegmentClock.isValid()) {
        m_accumulatedElapsedMs += m_activeSegmentClock.elapsed();
        m_activeSegmentClock.invalidate();
    }
    m_elapsedTimer->stop();

    if (m_runner->isRunning()) {
        setQueueStatus(QueueStatus::Pausing,
                       QStringLiteral("Đang tạm dừng an toàn (giữ tiến trình file .part)…"));
        m_runner->cancel();
        return;
    }

    if (m_activeIndex >= 0 && m_activeIndex < m_tasks.size()) {
        transitionTaskState(m_activeIndex, DownloadState::Paused);
    }
    setQueueStatus(QueueStatus::Paused,
                   QStringLiteral("Đã tạm dừng hàng đợi – bấm 'Tiếp tục' để tải tiếp từ file .part."));
    emitAggregateUpdate();
}

void DownloadQueueService::resume()
{
    if (m_status != QueueStatus::Paused) {
        return;
    }

    const BinaryLocation loc = m_locator.locateYtDlp();
    if (!loc.found) {
        emit logMessage(QStringLiteral("Không tìm thấy yt-dlp.exe khi tiếp tục tải."), false, true);
        return;
    }
    m_activeBinaryPath = loc.executablePath;
    m_audioService->runtimeLocator().setFfmpegOverride(m_locator.ffmpegOverride());
    m_pauseAfterAudioStep = false;

    m_activeSegmentClock.start();
    m_elapsedTimer->start();

    setQueueStatus(QueueStatus::Running,
                   QStringLiteral("Đang tiếp tục tải hàng đợi (--continue)…"));
    emitAggregateUpdate();

    QMetaObject::invokeMethod(this, &DownloadQueueService::dispatchNextTask, Qt::QueuedConnection);
}

void DownloadQueueService::stop()
{
    if (!isActive()) {
        return;
    }

    m_pauseAfterAudioStep = false;
    if (m_activeSegmentClock.isValid()) {
        m_accumulatedElapsedMs += m_activeSegmentClock.elapsed();
        m_activeSegmentClock.invalidate();
    }
    m_elapsedTimer->stop();

    for (int i = 0; i < m_tasks.size(); ++i) {
        if (i == m_activeIndex) {
            continue;
        }
        if (m_tasks[i].state == DownloadState::Queued
            || m_tasks[i].state == DownloadState::Paused) {
            transitionTaskState(i, DownloadState::Stopping);
            transitionTaskState(i, DownloadState::Stopped);
        }
    }

    if (m_runner->isRunning()) {
        if (m_activeIndex >= 0 && m_activeIndex < m_tasks.size()) {
            transitionTaskState(m_activeIndex, DownloadState::Stopping);
        }
        setQueueStatus(QueueStatus::Stopping,
                       QStringLiteral("Đang dừng tiến trình yt-dlp và bảo toàn file tạm (.part)…"));
        m_runner->cancel();
        return;
    }

    if (m_audioService && m_audioService->isBusy()) {
        if (m_activeIndex >= 0 && m_activeIndex < m_tasks.size()) {
            transitionTaskState(m_activeIndex, DownloadState::Stopping);
        }
        setQueueStatus(QueueStatus::Stopping,
                       QStringLiteral("Đang dừng xử lý âm thanh FFmpeg và giữ nguyên file video gốc…"));
        m_audioService->cancel();
        return;
    }

    if (m_activeIndex >= 0 && m_activeIndex < m_tasks.size()
        && !DownloadStateMachine::isTerminal(m_tasks[m_activeIndex].state)) {
        transitionTaskState(m_activeIndex, DownloadState::Stopping);
        transitionTaskState(m_activeIndex, DownloadState::Stopped);
    }

    finishQueueRun(QueueStatus::Stopped, QStringLiteral("Đã dừng hàng đợi tải."));
}

void DownloadQueueService::dispatchNextTask()
{
    if (m_status != QueueStatus::Running) {
        return;
    }

    int nextIdx = -1;
    for (int i = 0; i < m_tasks.size(); ++i) {
        if (m_tasks[i].state == DownloadState::Paused) {
            nextIdx = i;
            break;
        }
    }
    if (nextIdx < 0) {
        for (int i = 0; i < m_tasks.size(); ++i) {
            if (m_tasks[i].state == DownloadState::Queued) {
                nextIdx = i;
                break;
            }
        }
    }

    if (nextIdx < 0) {
        finishQueueRun(QueueStatus::Completed, QStringLiteral("Đã xử lý xong toàn bộ hàng đợi tải."));
        return;
    }

    m_activeIndex = nextIdx;
    m_recentStdErrLines.clear();
    m_activeArchiveSkipped = false;

    DownloadTask &task = m_tasks[m_activeIndex];
    const bool wasResumed = (task.state == DownloadState::Paused);
    transitionTaskState(m_activeIndex, DownloadState::Preparing);

    const ResolvedOutputSpec outSpec = FileSystem::prepareTaskOutput(m_options, task.video);
    if (!outSpec.ok) {
        task.errorMessage = outSpec.errorMessage;
        transitionTaskState(m_activeIndex, DownloadState::Failed);
        emit logMessage(
            QString("Không thể chuẩn bị thư mục cho video #%1: %2")
                .arg(task.rowIndex)
                .arg(task.errorMessage),
            false,
            true);
        emitAggregateUpdate();
        QMetaObject::invokeMethod(this, &DownloadQueueService::dispatchNextTask, Qt::QueuedConnection);
        return;
    }

    task.targetDirectory = outSpec.targetDirectory;
    task.outputTemplate = outSpec.outputTemplate;

    if (m_options.archiveEnabled && !task.video.id.isEmpty()
        && ArchiveRepository::loadArchivedIds(m_options.outputRoot, task.video.uploader).contains(task.video.id)) {
        task.skippedByArchive = true;
        task.progress.percent = 100.0;
        task.progress.speedBytesPerSecond = 0.0;
        task.progress.etaSeconds = 0;
        transitionTaskState(m_activeIndex, DownloadState::Completed);

        emit logMessage(
            QString("Bỏ qua video ID %1 – đã tải trước đó (downloaded.txt / file có sẵn).").arg(task.video.id),
            false,
            false);
        emitAggregateUpdate();
        QMetaObject::invokeMethod(this, &DownloadQueueService::dispatchNextTask, Qt::QueuedConnection);
        return;
    }

    transitionTaskState(m_activeIndex, DownloadState::Downloading);
    emit logMessage(
        wasResumed
            ? QString("Tiếp tục tải video: %1").arg(task.video.title)
            : QString("Bắt đầu tải video: %1").arg(task.video.title),
        false,
        false);
    emitAggregateUpdate();

    ProcessRunSpec spec;
    spec.executable = m_activeBinaryPath;
    spec.arguments = buildDownloadArgs(task, m_options);
    spec.timeoutMs = qMax(10000, m_options.taskTimeoutMs);
    m_runner->start(spec);
}

void DownloadQueueService::onStdOutLine(const QString &line)
{
    if (m_activeIndex < 0 || m_activeIndex >= m_tasks.size()) {
        return;
    }

    DownloadTask &task = m_tasks[m_activeIndex];
    const ParsedOutputEvent ev = ProgressParser::parseLine(line);

    switch (ev.type) {
    case ParsedOutputEvent::Type::Destination:
        task.capturedDestinationPath = ev.filePath;
        break;

    case ParsedOutputEvent::Type::AlreadyDownloaded:
        task.capturedDestinationPath = ev.filePath;
        task.progress.percent = 99.9;
        task.progress.etaSeconds = 0;
        emit taskUpdated(task.rowIndex, task);
        emitAggregateUpdate();
        break;

    case ParsedOutputEvent::Type::ArchiveSkipped:
        m_activeArchiveSkipped = true;
        task.skippedByArchive = true;
        task.progress.percent = 99.9;
        task.progress.etaSeconds = 0;
        emit taskUpdated(task.rowIndex, task);
        emitAggregateUpdate();
        break;

    case ParsedOutputEvent::Type::Progress:
        task.progress.percent = qBound(0.0, ev.progress.percent, 99.9);
        task.progress.downloadedBytes = ev.progress.downloadedBytes;
        task.progress.totalBytes = ev.progress.totalBytes;
        task.progress.speedBytesPerSecond = ev.progress.speedBytesPerSecond;
        task.progress.etaSeconds = ev.progress.etaSeconds;
        emit taskUpdated(task.rowIndex, task);
        emitAggregateUpdate();
        break;

    case ParsedOutputEvent::Type::Unrecognized:
        break;
    }
}

void DownloadQueueService::onStdErrLine(const QString &line)
{
    const QString safe = JsonParser::sanitizeLogText(line.trimmed());
    if (safe.isEmpty()) {
        return;
    }
    if (m_recentStdErrLines.size() >= 15) {
        m_recentStdErrLines.removeFirst();
    }
    m_recentStdErrLines.append(safe);
}

void DownloadQueueService::onRunnerFinished(const ProcessRunResult &result)
{
    if (m_activeIndex < 0 || m_activeIndex >= m_tasks.size()) {
        return;
    }

    DownloadTask &task = m_tasks[m_activeIndex];

    // 1. Confirmed Pause
    if (m_status == QueueStatus::Pausing) {
        task.progress.speedBytesPerSecond = 0.0;
        task.progress.etaSeconds = -1;
        transitionTaskState(m_activeIndex, DownloadState::Paused);

        const bool hasPart = FileSystem::hasPartFileForVideo(
            task.targetDirectory, task.capturedDestinationPath, task.video.id);
        emit logMessage(
            hasPart
                ? QString("Đã tạm dừng video '%1' (file tạm .part được giữ nguyên để tải tiếp).")
                      .arg(task.video.title)
                : QString("Đã tạm dừng video '%1'.").arg(task.video.title),
            true,
            false);

        setQueueStatus(QueueStatus::Paused,
                       QStringLiteral("Đã tạm dừng hàng đợi – bấm 'Tiếp tục' để tải tiếp."));
        emitAggregateUpdate();
        return;
    }

    // 2. Confirmed Stop
    if (m_status == QueueStatus::Stopping) {
        task.progress.speedBytesPerSecond = 0.0;
        task.progress.etaSeconds = -1;
        transitionTaskState(m_activeIndex, DownloadState::Stopping);
        transitionTaskState(m_activeIndex, DownloadState::Stopped);

        const bool hasPart = FileSystem::hasPartFileForVideo(
            task.targetDirectory, task.capturedDestinationPath, task.video.id);
        if (hasPart) {
            emit logMessage(
                QStringLiteral("Đã dừng tải và giữ nguyên file .part để có thể tiếp tục ở lần chạy sau."),
                true,
                false);
        }

        finishQueueRun(QueueStatus::Stopped, QStringLiteral("Đã dừng hàng đợi tải."));
        return;
    }

    // 3. Normal download finished: verify exit code == 0 and output file
    if (result.started && !result.timedOut && !result.cancelled && result.exitCode == 0) {
        if (m_activeArchiveSkipped) {
            task.skippedByArchive = true;
            task.progress.percent = 100.0;
            task.progress.speedBytesPerSecond = 0.0;
            task.progress.etaSeconds = 0;
            if (m_options.archiveEnabled && !task.video.id.isEmpty()) {
                ArchiveRepository::record(m_options.outputRoot, task.video.id, task.targetDirectory);
            }
            transitionTaskState(m_activeIndex, DownloadState::Completed);
            emit logMessage(
                QString("Video '%1' đã có trong archive – bỏ qua tải lại.").arg(task.video.title),
                false,
                false);
            emitAggregateUpdate();
            QMetaObject::invokeMethod(this, &DownloadQueueService::dispatchNextTask, Qt::QueuedConnection);
            return;
        }

        const QString verifiedFile = FileSystem::verifyFinalOutputFile(
            task.capturedDestinationPath, task.targetDirectory, task.video.id);
        if (!verifiedFile.isEmpty()) {
            task.finalOutputPath = verifiedFile;
            task.progress.speedBytesPerSecond = 0.0;
            task.progress.etaSeconds = 0;

            // Phase 4: Run FFmpeg noise filter if enabled
            if (m_options.audioNoiseEnabled) {
                task.progress.percent = 99.9;
                transitionTaskState(m_activeIndex, DownloadState::ProcessingAudio);
                emit logMessage(
                    QString("Đang xử lý trộn nhiễu âm thanh %1 (%2) cho '%3'…")
                        .arg(m_options.noiseType,
                             QString::number(m_options.noiseAmplitude, 'f', 3),
                             QFileInfo(verifiedFile).fileName()),
                    false,
                    false);
                emitAggregateUpdate();
                m_audioService->processVideoNoise(
                    verifiedFile, m_options.noiseType, m_options.noiseAmplitude);
                return;
            }

            task.progress.percent = 100.0;
            if (m_options.archiveEnabled && !task.video.id.isEmpty()) {
                ArchiveRepository::record(m_options.outputRoot, task.video.id, task.targetDirectory);
            }
            transitionTaskState(m_activeIndex, DownloadState::Completed);
            emit logMessage(
                QString("Hoàn tất tải: %1").arg(QFileInfo(verifiedFile).fileName()),
                false,
                false);
            emitAggregateUpdate();
            QMetaObject::invokeMethod(this, &DownloadQueueService::dispatchNextTask, Qt::QueuedConnection);
            return;
        }

        task.progress.speedBytesPerSecond = 0.0;
        task.progress.etaSeconds = -1;
        task.errorMessage = QStringLiteral(
            "yt-dlp kết thúc (mã 0) nhưng không xác nhận được file video đầu ra trên ổ đĩa.");
        transitionTaskState(m_activeIndex, DownloadState::Failed);
        emit logMessage(task.errorMessage, false, true);
        emitAggregateUpdate();
        QMetaObject::invokeMethod(this, &DownloadQueueService::dispatchNextTask, Qt::QueuedConnection);
        return;
    }

    // 4. Download failure
    task.progress.speedBytesPerSecond = 0.0;
    task.progress.etaSeconds = -1;

    const QString combinedStdErr = !m_recentStdErrLines.isEmpty()
        ? m_recentStdErrLines.join(QLatin1Char('\n'))
        : JsonParser::sanitizeLogText(QString::fromUtf8(result.stdErr).trimmed());

    task.technicalDetail = combinedStdErr;
    if (!result.started) {
        task.errorMessage = QStringLiteral("Không thể khởi chạy tiến trình yt-dlp.");
    } else if (result.timedOut) {
        task.errorMessage = QStringLiteral("Quá thời gian chờ tải video (timeout).");
    } else {
        task.errorMessage = classifyDownloadError(
            combinedStdErr, m_options.cookieBrowser, result.exitCode);
    }

    transitionTaskState(m_activeIndex, DownloadState::Failed);
    emit logMessage(
        QString("Lỗi tải '%1': %2").arg(task.video.title, task.errorMessage),
        false,
        true);
    emitAggregateUpdate();

    QMetaObject::invokeMethod(this, &DownloadQueueService::dispatchNextTask, Qt::QueuedConnection);
}

void DownloadQueueService::onAudioProcessingFinished(const AudioProcessResult &audioResult)
{
    if (m_activeIndex < 0 || m_activeIndex >= m_tasks.size()) {
        return;
    }

    DownloadTask &task = m_tasks[m_activeIndex];

    if (m_status == QueueStatus::Stopping || audioResult.errorCode == AudioErrorCode::Cancelled) {
        transitionTaskState(m_activeIndex, DownloadState::Stopping);
        transitionTaskState(m_activeIndex, DownloadState::Stopped);
        emit logMessage(audioResult.userMessage, true, false);
        finishQueueRun(QueueStatus::Stopped, QStringLiteral("Đã dừng hàng đợi tải."));
        return;
    }

    if (audioResult.ok) {
        task.finalOutputPath = audioResult.outputFilePath;
        task.progress.percent = 100.0;
        if (m_options.archiveEnabled && !task.video.id.isEmpty()) {
            ArchiveRepository::record(m_options.outputRoot, task.video.id, task.targetDirectory);
        }
        transitionTaskState(m_activeIndex, DownloadState::Completed);
        emit logMessage(audioResult.userMessage, false, false);
    } else {
        task.finalOutputPath = audioResult.outputFilePath;
        task.errorMessage = audioResult.userMessage;
        task.technicalDetail = audioResult.technicalDetail;
        transitionTaskState(m_activeIndex, DownloadState::Failed);
        emit logMessage(audioResult.userMessage, false, true);
    }

    emitAggregateUpdate();

    if (m_pauseAfterAudioStep || m_status == QueueStatus::Pausing) {
        m_pauseAfterAudioStep = false;
        if (m_activeSegmentClock.isValid()) {
            m_accumulatedElapsedMs += m_activeSegmentClock.elapsed();
            m_activeSegmentClock.invalidate();
        }
        m_elapsedTimer->stop();
        setQueueStatus(QueueStatus::Paused,
                       QStringLiteral("Đã tạm dừng hàng đợi sau khi hoàn tất xử lý âm thanh mục hiện tại."));
        emitAggregateUpdate();
        return;
    }

    QMetaObject::invokeMethod(this, &DownloadQueueService::dispatchNextTask, Qt::QueuedConnection);
}

void DownloadQueueService::onElapsedTick()
{
    if (m_status == QueueStatus::Running) {
        emitAggregateUpdate();
    }
}

void DownloadQueueService::setQueueStatus(QueueStatus nextStatus, const QString &message)
{
    m_status = nextStatus;
    emit queueStatusChanged(m_status, message);
}

bool DownloadQueueService::transitionTaskState(int taskIdx, DownloadState nextState)
{
    if (taskIdx < 0 || taskIdx >= m_tasks.size()) {
        return false;
    }
    DownloadTask &task = m_tasks[taskIdx];
    if (!DownloadStateMachine::transition(task.state, nextState)) {
        return false;
    }
    emit taskUpdated(task.rowIndex, task);
    return true;
}

qint64 DownloadQueueService::currentElapsedSeconds() const
{
    qint64 totalMs = m_accumulatedElapsedMs;
    if (m_status == QueueStatus::Running && m_activeSegmentClock.isValid()) {
        totalMs += m_activeSegmentClock.elapsed();
    }
    return qMax<qint64>(0, totalMs / 1000);
}

QueueAggregateProgress DownloadQueueService::aggregateProgress() const
{
    QueueAggregateProgress agg;
    agg.totalTasks = static_cast<int>(m_tasks.size());
    agg.elapsedSeconds = currentElapsedSeconds();

    if (m_tasks.isEmpty()) {
        return agg;
    }

    double sumPercent = 0.0;
    for (int i = 0; i < m_tasks.size(); ++i) {
        const DownloadTask &t = m_tasks[i];
        switch (t.state) {
        case DownloadState::Completed:
            ++agg.completedTasks;
            sumPercent += 100.0;
            break;
        case DownloadState::Failed:
            ++agg.failedTasks;
            sumPercent += qBound(0.0, t.progress.percent, 99.9);
            break;
        case DownloadState::Stopped:
            ++agg.stoppedTasks;
            sumPercent += qBound(0.0, t.progress.percent, 99.9);
            break;
        case DownloadState::Downloading:
        case DownloadState::Paused:
        case DownloadState::ProcessingAudio:
        case DownloadState::Stopping:
            sumPercent += qBound(0.0, t.progress.percent, 99.9);
            break;
        case DownloadState::Queued:
        case DownloadState::Preparing:
            break;
        }
    }

    agg.overallPercent = qBound(0.0, sumPercent / static_cast<double>(m_tasks.size()), 100.0);

    if (m_status == QueueStatus::Running
        && m_activeIndex >= 0 && m_activeIndex < m_tasks.size()
        && m_tasks[m_activeIndex].state == DownloadState::Downloading) {
        agg.currentSpeedBytesPerSec = m_tasks[m_activeIndex].progress.speedBytesPerSecond;
        agg.currentEtaSeconds = m_tasks[m_activeIndex].progress.etaSeconds;
    }

    return agg;
}

void DownloadQueueService::emitAggregateUpdate()
{
    emit aggregateProgressChanged(aggregateProgress());
}

void DownloadQueueService::finishQueueRun(QueueStatus terminalStatus, const QString &message)
{
    if (m_activeSegmentClock.isValid()) {
        m_accumulatedElapsedMs += m_activeSegmentClock.elapsed();
        m_activeSegmentClock.invalidate();
    }
    m_elapsedTimer->stop();
    m_activeIndex = -1;

    const QueueAggregateProgress finalAgg = aggregateProgress();
    QString summaryText = message;
    if (terminalStatus == QueueStatus::Completed) {
        if (finalAgg.failedTasks > 0) {
            summaryText = QString("Hoàn tất hàng đợi: %1/%2 thành công, %3 lỗi")
                              .arg(finalAgg.completedTasks)
                              .arg(finalAgg.totalTasks)
                              .arg(finalAgg.failedTasks);
        } else {
            summaryText = QString("Hoàn tất tải %1/%2 video")
                              .arg(finalAgg.completedTasks)
                              .arg(finalAgg.totalTasks);
        }
    }

    setQueueStatus(terminalStatus, summaryText);
    emit aggregateProgressChanged(finalAgg);
    emit queueFinished(finalAgg);
}

QString DownloadQueueService::classifyDownloadError(const QString &stdErrText,
                                                    CookieBrowser cookieBrowser,
                                                    int exitCode)
{
    const QString lower = stdErrText.toLower();

    if (lower.contains(QLatin1String("no space left"))
        || lower.contains(QLatin1String("disk full"))
        || lower.contains(QLatin1String("not enough space"))) {
        return QStringLiteral("Ổ đĩa lưu trữ đã đầy. Hãy giải phóng dung lượng rồi bấm tải lại (--continue sẽ nối tiếp file dở).");
    }

    if (lower.contains(QLatin1String("permission denied"))
        || lower.contains(QLatin1String("access is denied"))) {
        if (lower.contains(QLatin1String("cookie"))) {
            return QString("Không đọc được cookies %1 (đang bị khóa). Hãy đóng trình duyệt hoặc đổi tùy chọn cookies.")
                .arg(cookieBrowserDisplayName(cookieBrowser));
        }
        return QStringLiteral("Không có quyền ghi file vào thư mục đầu ra. Hãy chọn thư mục lưu khác.");
    }

    if (lower.contains(QLatin1String("cookie"))
        && (lower.contains(QLatin1String("could not copy"))
            || lower.contains(QLatin1String("database is locked"))
            || lower.contains(QLatin1String("dpapi"))
            || lower.contains(QLatin1String("app-bound")))) {
        return QString("Lỗi truy cập cookies %1. Hãy đóng trình duyệt hoặc chuyển sang 'Không dùng cookies'.")
            .arg(cookieBrowserDisplayName(cookieBrowser));
    }

    if (lower.contains(QLatin1String("private")) || lower.contains(QLatin1String("login required"))
        || lower.contains(QLatin1String("403"))) {
        return QStringLiteral("Video yêu cầu quyền truy cập / đăng nhập (HTTP 403/Private). Hãy thử bật Cookies trình duyệt.");
    }

    if (lower.contains(QLatin1String("404")) || lower.contains(QLatin1String("not available"))) {
        return QStringLiteral("Video không còn tồn tại hoặc bị giới hạn khu vực (404).");
    }

    if (lower.contains(QLatin1String("timed out")) || lower.contains(QLatin1String("connection"))
        || lower.contains(QLatin1String("network")) || lower.contains(QLatin1String("reset by peer"))) {
        return QStringLiteral("Gián đoạn kết nối mạng khi đang tải. Có thể tải lại để tiếp tục từ file .part.");
    }

    if (exitCode < 0) {
        return QStringLiteral("Tiến trình yt-dlp kết thúc bất thường (crash).");
    }

    return QString("yt-dlp trả về mã lỗi %1.").arg(exitCode);
}
