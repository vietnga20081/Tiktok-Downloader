#include "services/ScanService.h"
#include "infrastructure/ArchiveRepository.h"
#include "infrastructure/JsonParser.h"

#include <QMetaObject>
#include <QtGlobal>

ScanService::ScanService(IYtDlpRunner *customRunner, QObject *parent)
    : QObject(parent)
    , m_runner(customRunner)
{
    if (!m_runner) {
        m_runner = new YtDlpProcess(this);
    }
    connect(m_runner, &IYtDlpRunner::finished,
            this, &ScanService::onRunnerFinished);
}

RuntimeLocator &ScanService::runtimeLocator()
{
    return m_locator;
}

const RuntimeLocator &ScanService::runtimeLocator() const
{
    return m_locator;
}

bool ScanService::isBusy() const
{
    return m_step != ActiveStep::Idle;
}

QString ScanService::cachedYtDlpVersion() const
{
    return m_cachedVersion;
}

QStringList ScanService::buildResolveChannelArgs(const QString &targetUrl,
                                                 CookieBrowser cookieBrowser)
{
    QStringList args{
        QStringLiteral("--encoding"), QStringLiteral("utf-8"),
        QStringLiteral("--no-color"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("--socket-timeout"), QStringLiteral("15"),
        QStringLiteral("--playlist-items"), QStringLiteral("1"),
        QStringLiteral("--skip-download"),
        QStringLiteral("--print"), QStringLiteral("channel_id")
    };

    const QString cookieArg = cookieBrowserToCliName(cookieBrowser);
    if (!cookieArg.isEmpty()) {
        args << QStringLiteral("--cookies-from-browser") << cookieArg;
    }

    args << QStringLiteral("--") << targetUrl;
    return args;
}

QStringList ScanService::buildDumpJsonRangeArgs(const QString &targetSpec,
                                                int startIndex,
                                                int endIndex,
                                                CookieBrowser cookieBrowser)
{
    const int safeStart = qBound(1, startIndex, kMaxDeepScanDepth);
    const int safeEnd = qBound(safeStart, endIndex, kMaxDeepScanDepth);

    QStringList args{
        QStringLiteral("--encoding"), QStringLiteral("utf-8"),
        QStringLiteral("--no-color"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("--socket-timeout"), QStringLiteral("20"),
        QStringLiteral("--dump-single-json"),
        QStringLiteral("--flat-playlist"),
        QStringLiteral("--playlist-items"), QString("%1:%2").arg(safeStart).arg(safeEnd)
    };

    const QString cookieArg = cookieBrowserToCliName(cookieBrowser);
    if (!cookieArg.isEmpty()) {
        args << QStringLiteral("--cookies-from-browser") << cookieArg;
    }

    args << QStringLiteral("--") << targetSpec;
    return args;
}

QStringList ScanService::buildDumpJsonArgs(const QString &targetSpec,
                                           int maxVideos,
                                           CookieBrowser cookieBrowser)
{
    const int boundedLimit = qBound(1, maxVideos, 500);
    return buildDumpJsonRangeArgs(targetSpec, 1, boundedLimit, cookieBrowser);
}

int ScanService::computeInitialWindowEnd() const
{
    const int targetCount = qBound(1, m_currentRequest.maxVideos, 500);
    if (!m_currentRequest.skipDownloaded || m_isSingleItemDirectScan) {
        return targetCount;
    }

    const int knownArchived = static_cast<int>(m_excludedIds.size());
    if (knownArchived <= 0) {
        return targetCount;
    }

    // If folder has a modest per-channel history (<= 100 items), cover archived + target + buffer in 1 pass!
    if (knownArchived <= 100) {
        return qMin(kMaxDeepScanDepth, targetCount + knownArchived + 15);
    }

    // Large shared archive across many channels: start with 100 and expand adaptively if needed
    return qMin(kMaxDeepScanDepth, qMax(targetCount * 2, 100));
}

void ScanService::refreshExcludedIdsForChannel(const QString &uploader)
{
    if (!m_currentRequest.skipDownloaded) {
        return;
    }
    if (!m_currentRequest.outputRoot.trimmed().isEmpty()) {
        const QSet<QString> diskIds = ArchiveRepository::loadArchivedIds(
            m_currentRequest.outputRoot, uploader, m_resolvedChannelId);
        m_excludedIds.unite(diskIds);
    }
}

void ScanService::checkYtDlpVersion(int timeoutMs)
{
    if (isBusy()) {
        return;
    }

    const BinaryLocation loc = m_locator.locateYtDlp();
    if (!loc.found) {
        const QString msg = QStringLiteral(
            "Không tìm thấy yt-dlp.exe trong thư mục ứng dụng, runtime cache hoặc PATH.");
        QMetaObject::invokeMethod(this, [this, msg] {
            emit ytDlpVersionChecked(false, msg, QString());
        }, Qt::QueuedConnection);
        return;
    }

    m_step = ActiveStep::VersionCheck;
    m_activeBinaryPath = loc.executablePath;

    ProcessRunSpec spec;
    spec.executable = loc.executablePath;
    spec.arguments = {QStringLiteral("--version")};
    spec.timeoutMs = qMax(2000, timeoutMs);
    m_runner->start(spec);
}

void ScanService::resolveChannelIdOnly(const QString &rawUrl,
                                       CookieBrowser cookieBrowser,
                                       int timeoutMs)
{
    if (isBusy()) {
        return;
    }

    const TikTokUrlValidation urlCheck = JsonParser::validateTikTokUrl(rawUrl);
    if (!urlCheck.valid) {
        QMetaObject::invokeMethod(this, [this, urlCheck] {
            emit channelResolveFailed(urlCheck.errorMessage);
        }, Qt::QueuedConnection);
        return;
    }

    const BinaryLocation loc = m_locator.locateYtDlp();
    if (!loc.found) {
        QMetaObject::invokeMethod(this, [this] {
            emit channelResolveFailed(
                QStringLiteral("Không tìm thấy yt-dlp.exe. Vui lòng đặt yt-dlp.exe cạnh ứng dụng hoặc thêm vào PATH."));
        }, Qt::QueuedConnection);
        return;
    }

    m_currentRequest = ScanRequest{};
    m_currentRequest.rawUrl = rawUrl;
    m_currentRequest.cookieBrowser = cookieBrowser;
    m_urlInfo = urlCheck;
    m_activeBinaryPath = loc.executablePath;
    m_step = ActiveStep::StandaloneChannelResolve;

    emit progressMessage(QStringLiteral("Đang phân giải Channel ID / secUid từ đường dẫn…"));

    ProcessRunSpec spec;
    spec.executable = loc.executablePath;
    spec.arguments = buildResolveChannelArgs(urlCheck.normalizedUrl, cookieBrowser);
    spec.timeoutMs = qMax(3000, timeoutMs);
    m_runner->start(spec);
}

void ScanService::startScan(const ScanRequest &request)
{
    if (isBusy()) {
        return;
    }

    m_currentRequest = request;
    m_currentRequest.maxVideos = qBound(1, request.maxVideos, 500);
    m_urlInfo = TikTokUrlValidation{};
    m_resolvedChannelId.clear();
    m_detectedUploader.clear();
    m_primaryTarget.clear();
    m_secondaryTarget.clear();

    m_isSingleItemDirectScan = false;
    m_sliceStart = 1;
    m_sliceEnd = m_currentRequest.maxVideos;
    m_skippedDuplicatesTotal = 0;
    m_totalInspectedCount = 0;
    m_excludedIds = request.excludedVideoIds;
    m_seenIdsAcrossBatches.clear();
    m_seenUrlsAcrossBatches.clear();
    m_collectedNewVideos.clear();
    m_collectedArchivedVideos.clear();

    const QString trimmedUrl = request.rawUrl.trimmed();
    const QString trimmedChannel = request.manualChannelId.trimmed();

    if (trimmedUrl.isEmpty() && trimmedChannel.isEmpty()) {
        ScanResult err;
        err.errorCode = ScanErrorCode::InvalidInput;
        err.userMessage = QStringLiteral("Vui lòng nhập đường dẫn TikTok hoặc Channel ID / secUid.");
        QMetaObject::invokeMethod(this, [this, err] {
            emit scanFinished(err);
        }, Qt::QueuedConnection);
        return;
    }

    if (!trimmedUrl.isEmpty()) {
        m_urlInfo = JsonParser::validateTikTokUrl(trimmedUrl);
        if (!m_urlInfo.valid) {
            ScanResult err;
            err.errorCode = ScanErrorCode::InvalidInput;
            err.userMessage = m_urlInfo.errorMessage;
            QMetaObject::invokeMethod(this, [this, err] {
                emit scanFinished(err);
            }, Qt::QueuedConnection);
            return;
        }
    }

    if (!trimmedChannel.isEmpty() && !JsonParser::isValidChannelIdentifier(trimmedChannel)) {
        ScanResult err;
        err.errorCode = ScanErrorCode::InvalidInput;
        err.userMessage = QStringLiteral(
            "Channel ID / secUid chứa ký tự không hợp lệ. Chỉ chấp nhận chữ cái, chữ số và các ký tự @ . _ -");
        QMetaObject::invokeMethod(this, [this, err] {
            emit scanFinished(err);
        }, Qt::QueuedConnection);
        return;
    }

    const BinaryLocation loc = m_locator.locateYtDlp();
    if (!loc.found) {
        ScanResult err;
        err.errorCode = ScanErrorCode::BinaryNotFound;
        err.userMessage = QStringLiteral(
            "Không tìm thấy yt-dlp.exe. Hãy đặt yt-dlp.exe cùng thư mục với ứng dụng hoặc cài đặt vào PATH hệ thống.");
        err.technicalDetail = QString("Đã kiểm tra: %1").arg(loc.searchedLocations.join(", "));
        QMetaObject::invokeMethod(this, [this, err] {
            emit scanFinished(err);
        }, Qt::QueuedConnection);
        return;
    }
    m_activeBinaryPath = loc.executablePath;

    refreshExcludedIdsForChannel(m_urlInfo.extractedHandle);

    // Case 1: Manual Channel ID provided
    if (!trimmedChannel.isEmpty()) {
        m_resolvedChannelId = trimmedChannel;
        refreshExcludedIdsForChannel(m_urlInfo.extractedHandle);

        if (trimmedChannel.startsWith(QLatin1Char('@'))) {
            m_primaryTarget = QString("https://www.tiktok.com/%1").arg(trimmedChannel);
        } else {
            m_primaryTarget = QString("tiktokuser:%1").arg(trimmedChannel);
        }
        if (m_urlInfo.valid && m_urlInfo.isProfile && m_urlInfo.normalizedUrl != m_primaryTarget) {
            m_secondaryTarget = m_urlInfo.normalizedUrl;
        }

        const int firstEnd = computeInitialWindowEnd();
        emit progressMessage(QString("Đang quét kênh theo Channel ID (%1)…").arg(trimmedChannel));
        runDumpJsonRangeStep(m_primaryTarget, 1, firstEnd, ActiveStep::ScanDumpJson);
        return;
    }

    // Case 2: Single Video URL with maxVideos == 1 -> scan that 1 video directly
    if (m_urlInfo.isSingleVideo && m_currentRequest.maxVideos == 1) {
        m_isSingleItemDirectScan = true;
        m_primaryTarget = m_urlInfo.normalizedUrl;
        emit progressMessage(QStringLiteral("Đang lấy thông tin video đơn…"));
        runDumpJsonRangeStep(m_primaryTarget, 1, 1, ActiveStep::ScanDumpJson);
        return;
    }

    // Case 3: Profile URL OR Video URL with maxVideos > 1 -> resolve channel_id first
    m_primaryTarget = m_urlInfo.normalizedUrl;
    m_step = ActiveStep::ScanResolveChannel;

    if (!m_urlInfo.extractedHandle.isEmpty()) {
        emit progressMessage(
            QString("Đang phân giải Channel ID cho kênh @%1…").arg(m_urlInfo.extractedHandle));
    } else {
        emit progressMessage(QStringLiteral("Đang phân giải Channel ID từ đường dẫn TikTok…"));
    }

    ProcessRunSpec resolveSpec;
    resolveSpec.executable = m_activeBinaryPath;
    resolveSpec.arguments = buildResolveChannelArgs(
        m_urlInfo.normalizedUrl, m_currentRequest.cookieBrowser);
    resolveSpec.timeoutMs = qMax(3000, m_currentRequest.resolveTimeoutMs);
    m_runner->start(resolveSpec);
}

void ScanService::cancel()
{
    if (!isBusy()) {
        return;
    }
    m_runner->cancel();
}

void ScanService::runDumpJsonRangeStep(const QString &targetSpec,
                                       int startIndex,
                                       int endIndex,
                                       ActiveStep step)
{
    m_step = step;
    m_sliceStart = qBound(1, startIndex, kMaxDeepScanDepth);
    m_sliceEnd = qBound(m_sliceStart, endIndex, kMaxDeepScanDepth);

    ProcessRunSpec spec;
    spec.executable = m_activeBinaryPath;
    spec.arguments = buildDumpJsonRangeArgs(
        targetSpec, m_sliceStart, m_sliceEnd, m_currentRequest.cookieBrowser);
    spec.timeoutMs = qMax(5000, m_currentRequest.scanTimeoutMs);
    m_runner->start(spec);
}

void ScanService::onRunnerFinished(const ProcessRunResult &runResult)
{
    const ActiveStep completedStep = m_step;
    m_step = ActiveStep::Idle;

    const QString stdOutText = QString::fromUtf8(runResult.stdOut).trimmed();
    const QString rawStdErr = QString::fromUtf8(runResult.stdErr).trimmed();
    const QString safeStdErr = JsonParser::sanitizeLogText(rawStdErr);

    if (completedStep == ActiveStep::VersionCheck) {
        if (runResult.started && !runResult.cancelled && !runResult.timedOut
            && runResult.exitCode == 0 && !stdOutText.isEmpty()) {
            m_cachedVersion = stdOutText.section(QLatin1Char('\n'), 0, 0).trimmed();
            emit ytDlpVersionChecked(true, m_cachedVersion, m_activeBinaryPath);
        } else {
            const QString err = !safeStdErr.isEmpty()
                ? safeStdErr
                : QStringLiteral("Không thể kiểm tra phiên bản yt-dlp.");
            emit ytDlpVersionChecked(false, err, m_activeBinaryPath);
        }
        return;
    }

    if (completedStep == ActiveStep::StandaloneChannelResolve) {
        if (runResult.cancelled) {
            emit channelResolveFailed(QStringLiteral("Đã hủy phân giải Channel ID."));
            return;
        }
        if (runResult.timedOut) {
            emit channelResolveFailed(QStringLiteral("Quá thời gian chờ khi phân giải Channel ID."));
            return;
        }
        const QString firstLine = stdOutText.section(QLatin1Char('\n'), 0, 0).trimmed();
        if (runResult.started && runResult.exitCode == 0
            && !firstLine.isEmpty() && firstLine != QLatin1String("NA")
            && firstLine != QLatin1String("None")
            && JsonParser::isValidChannelIdentifier(firstLine)) {
            emit channelIdResolved(firstLine);
        } else {
            emit channelResolveFailed(
                buildUserFriendlyBackendError(safeStdErr, m_currentRequest.cookieBrowser, runResult.exitCode));
        }
        return;
    }

    if (completedStep == ActiveStep::ScanResolveChannel) {
        if (runResult.cancelled) {
            ScanResult cancelled;
            cancelled.errorCode = ScanErrorCode::Cancelled;
            cancelled.userMessage = QStringLiteral("Đã dừng quét theo yêu cầu người dùng.");
            emit scanFinished(cancelled);
            return;
        }
        if (!runResult.started) {
            ScanResult startErr;
            startErr.errorCode = ScanErrorCode::ProcessStartFailed;
            startErr.userMessage = QStringLiteral("Không thể khởi chạy tiến trình yt-dlp.");
            startErr.technicalDetail = runResult.errorString;
            emit scanFinished(startErr);
            return;
        }
        if (isCookieFailure(rawStdErr)) {
            ScanResult cookieErr;
            cookieErr.errorCode = ScanErrorCode::CookieAccessError;
            cookieErr.userMessage = buildUserFriendlyBackendError(
                safeStdErr, m_currentRequest.cookieBrowser, runResult.exitCode);
            cookieErr.technicalDetail = safeStdErr;
            emit scanFinished(cookieErr);
            return;
        }

        const QString candidateId = stdOutText.section(QLatin1Char('\n'), 0, 0).trimmed();
        if (!runResult.timedOut && runResult.exitCode == 0
            && !candidateId.isEmpty()
            && candidateId != QLatin1String("NA")
            && candidateId != QLatin1String("None")
            && JsonParser::isValidChannelIdentifier(candidateId)) {
            m_resolvedChannelId = candidateId;
            refreshExcludedIdsForChannel(m_urlInfo.extractedHandle);
            emit channelIdResolved(candidateId);
            m_primaryTarget = QString("tiktokuser:%1").arg(candidateId);
            m_secondaryTarget = m_urlInfo.isProfile ? m_urlInfo.normalizedUrl : QString();
        } else if (!m_urlInfo.extractedHandle.isEmpty()) {
            m_primaryTarget = QString("https://www.tiktok.com/@%1").arg(m_urlInfo.extractedHandle);
            m_secondaryTarget = (m_urlInfo.normalizedUrl != m_primaryTarget)
                ? m_urlInfo.normalizedUrl
                : QString();
        } else {
            m_primaryTarget = m_urlInfo.normalizedUrl;
            m_secondaryTarget.clear();
        }

        const int firstEnd = computeInitialWindowEnd();
        if (m_currentRequest.skipDownloaded && firstEnd > m_currentRequest.maxVideos) {
            emit progressMessage(
                QString("Đang quét thông minh (mục 1–%1) để tìm đủ %2 video chưa tải…")
                    .arg(firstEnd)
                    .arg(m_currentRequest.maxVideos));
        } else {
            emit progressMessage(
                QString("Đang quét danh sách video (tối đa %1 video)…")
                    .arg(m_currentRequest.maxVideos));
        }

        runDumpJsonRangeStep(m_primaryTarget, 1, firstEnd, ActiveStep::ScanDumpJson);
        return;
    }

    if (completedStep == ActiveStep::ScanDumpJson
        || completedStep == ActiveStep::ScanRetryFallbackTarget) {
        if (runResult.cancelled) {
            ScanResult cancelled;
            cancelled.errorCode = ScanErrorCode::Cancelled;
            cancelled.userMessage = QStringLiteral("Đã dừng quét danh sách video.");
            emit scanFinished(cancelled);
            return;
        }

        if (!runResult.started) {
            ScanResult startErr;
            startErr.errorCode = ScanErrorCode::ProcessStartFailed;
            startErr.userMessage = QStringLiteral(
                "Không thể khởi chạy yt-dlp. Hãy kiểm tra quyền thực thi hoặc phần mềm diệt virus.");
            startErr.technicalDetail = runResult.errorString;
            emit scanFinished(startErr);
            return;
        }

        if (isCookieFailure(rawStdErr)) {
            ScanResult cookieErr;
            cookieErr.errorCode = ScanErrorCode::CookieAccessError;
            cookieErr.userMessage = buildUserFriendlyBackendError(
                safeStdErr, m_currentRequest.cookieBrowser, runResult.exitCode);
            cookieErr.technicalDetail = safeStdErr;
            emit scanFinished(cookieErr);
            return;
        }

        if (!runResult.timedOut && !runResult.outputTruncated
            && runResult.exitCode == 0 && !runResult.stdOut.trimmed().isEmpty()) {
            handleBatchJsonResult(runResult);
            return;
        }

        // If a later deep-scan expansion batch failed after we already collected valid videos, return what we found!
        if (m_sliceStart > 1 && (!m_collectedNewVideos.isEmpty() || !m_collectedArchivedVideos.isEmpty())) {
            emitCompletedSmartScan(false);
            return;
        }

        // Retry secondary profile URL once if tiktokuser:<channelId> failed on first batch
        if (completedStep == ActiveStep::ScanDumpJson && m_sliceStart == 1
            && !m_secondaryTarget.isEmpty() && !runResult.timedOut) {
            const QString retryUrl = m_secondaryTarget;
            m_secondaryTarget.clear();
            m_primaryTarget = retryUrl;
            emit progressMessage(QStringLiteral("Đang thử quét lại trực tiếp qua URL hồ sơ…"));
            runDumpJsonRangeStep(m_primaryTarget, 1, m_sliceEnd, ActiveStep::ScanRetryFallbackTarget);
            return;
        }

        finalizeScanFailureOrFallback(runResult);
    }
}

void ScanService::handleBatchJsonResult(const ProcessRunResult &runResult)
{
    const int requestedSliceLen = qMax(1, m_sliceEnd - m_sliceStart + 1);
    const JsonScanParseResult parsed = JsonParser::parseScanJson(runResult.stdOut, requestedSliceLen + 50);

    if (!parsed.ok) {
        if (m_sliceStart > 1 && (!m_collectedNewVideos.isEmpty() || !m_collectedArchivedVideos.isEmpty())) {
            emitCompletedSmartScan(false);
            return;
        }

        if (m_urlInfo.valid && m_urlInfo.isSingleVideo) {
            ScanResult fallback;
            fallback.ok = true;
            fallback.usedSingleVideoFallback = true;
            fallback.resolvedChannelId = m_resolvedChannelId;
            fallback.videos.append(makeFallbackSingleVideoItem(m_urlInfo));
            fallback.userMessage = QStringLiteral(
                "Dữ liệu JSON từ yt-dlp bị lỗi; đã đưa đường dẫn video đơn vào danh sách theo chế độ dự phòng.");
            fallback.technicalDetail = parsed.errorMessage;
            emit scanFinished(fallback);
            return;
        }

        ScanResult err;
        err.errorCode = ScanErrorCode::JsonParseError;
        err.userMessage = QStringLiteral(
            "Không đọc được dữ liệu danh sách trả về từ yt-dlp. Hãy cập nhật yt-dlp lên bản mới nhất.");
        err.technicalDetail = parsed.errorMessage;
        emit scanFinished(err);
        return;
    }

    if (m_resolvedChannelId.isEmpty() && !parsed.channelId.isEmpty()) {
        m_resolvedChannelId = parsed.channelId;
        emit channelIdResolved(m_resolvedChannelId);
    }
    if (m_detectedUploader.isEmpty() && !parsed.uploader.isEmpty()) {
        m_detectedUploader = parsed.uploader;
    }

    // Refresh archive set in case newly discovered uploader/channelId unlocked an @uploader/downloaded.txt folder
    refreshExcludedIdsForChannel(m_detectedUploader);

    m_skippedDuplicatesTotal += parsed.skippedDuplicates;

    for (const VideoItem &item : parsed.videos) {
        const QString canonicalUrl = JsonParser::canonicalizeVideoUrl(item.webpageUrl);
        if ((!item.id.isEmpty() && m_seenIdsAcrossBatches.contains(item.id))
            || m_seenUrlsAcrossBatches.contains(canonicalUrl)) {
            ++m_skippedDuplicatesTotal;
            continue;
        }

        if (!item.id.isEmpty()) {
            m_seenIdsAcrossBatches.insert(item.id);
        }
        m_seenUrlsAcrossBatches.insert(canonicalUrl);
        ++m_totalInspectedCount;

        const bool isArchived = m_currentRequest.skipDownloaded
                                && !item.id.isEmpty()
                                && m_excludedIds.contains(item.id);
        if (isArchived) {
            m_collectedArchivedVideos.append(item);
        } else {
            if (m_collectedNewVideos.size() < m_currentRequest.maxVideos) {
                m_collectedNewVideos.append(item);
            }
        }
    }

    const int targetNewCount = m_currentRequest.maxVideos;
    const bool reachedTargetNew = (m_collectedNewVideos.size() >= targetNewCount);
    const bool reachedEndOfChannel = m_isSingleItemDirectScan
                                     || (parsed.rawEntryCount < requestedSliceLen)
                                     || parsed.videos.isEmpty();
    const bool reachedSafetyDepth = (m_sliceEnd >= kMaxDeepScanDepth);

    // Adaptive expansion: if skipDownloaded is ON, we still need more new videos, and channel has more items -> dig deeper!
    if (m_currentRequest.skipDownloaded && !reachedTargetNew && !reachedEndOfChannel && !reachedSafetyDepth) {
        const int nextStart = m_sliceEnd + 1;
        const int missingCount = targetNewCount - static_cast<int>(m_collectedNewVideos.size());
        // Grow step size progressively (min 80, scaling up) so deep channels finish in very few passes
        const int stepSpan = qMax(80, qMax(requestedSliceLen * 2, missingCount * 3));
        const int nextEnd = qMin(kMaxDeepScanDepth, nextStart + stepSpan - 1);

        emit progressMessage(
            QString("Đã vượt qua %1 video cũ (tìm thấy %2/%3 video mới) – đang quét sâu tiếp mục %4–%5…")
                .arg(m_collectedArchivedVideos.size())
                .arg(m_collectedNewVideos.size())
                .arg(targetNewCount)
                .arg(nextStart)
                .arg(nextEnd));

        runDumpJsonRangeStep(m_primaryTarget, nextStart, nextEnd, ActiveStep::ScanDumpJson);
        return;
    }

    if (m_collectedNewVideos.isEmpty() && m_collectedArchivedVideos.isEmpty()) {
        if (m_urlInfo.valid && m_urlInfo.isSingleVideo) {
            ScanResult fallback;
            fallback.ok = true;
            fallback.usedSingleVideoFallback = true;
            fallback.resolvedChannelId = m_resolvedChannelId;
            fallback.videos.append(makeFallbackSingleVideoItem(m_urlInfo));
            fallback.userMessage = QStringLiteral(
                "Không trích xuất được metadata chi tiết; đã thêm URL video đơn vào danh sách.");
            emit scanFinished(fallback);
            return;
        }

        ScanResult emptyErr;
        emptyErr.errorCode = ScanErrorCode::NoVideosFound;
        emptyErr.resolvedChannelId = m_resolvedChannelId;
        emptyErr.userMessage = QStringLiteral(
            "Không tìm thấy video công khai nào trong kênh/đường dẫn này. Nếu kênh yêu cầu đăng nhập, hãy thử bật Cookies.");
        emit scanFinished(emptyErr);
        return;
    }

    emitCompletedSmartScan(reachedEndOfChannel);
}

void ScanService::emitCompletedSmartScan(bool reachedEnd)
{
    ScanResult okRes;
    okRes.ok = true;
    okRes.resolvedChannelId = m_resolvedChannelId;
    okRes.uploaderName = m_detectedUploader;
    okRes.videos = m_collectedNewVideos;
    okRes.archivedVideos = m_collectedArchivedVideos;
    okRes.skippedDuplicates = m_skippedDuplicatesTotal;
    okRes.skippedArchivedCount = static_cast<int>(m_collectedArchivedVideos.size());
    okRes.totalInspectedCount = m_totalInspectedCount;
    okRes.reachedChannelEnd = reachedEnd;

    if (okRes.skippedArchivedCount > 0) {
        if (okRes.videos.isEmpty()) {
            okRes.userMessage = reachedEnd
                ? QString("Đã kiểm tra toàn bộ %1 video của kênh – tất cả đều đã tải trước đó, không còn video mới.")
                      .arg(okRes.totalInspectedCount)
                : QString("Đã kiểm tra %1 video gần nhất – tất cả đều đã tải trước đó.")
                      .arg(okRes.totalInspectedCount);
        } else {
            okRes.userMessage = QString("Đã tìm thấy %1 video mới (tự động vượt qua %2 video đã tải trên tổng %3 mục kiểm tra).")
                                    .arg(okRes.videos.size())
                                    .arg(okRes.skippedArchivedCount)
                                    .arg(okRes.totalInspectedCount);
        }
    } else {
        okRes.userMessage = QString("Đã quét thành công %1 video.").arg(okRes.videos.size());
    }

    emit scanFinished(okRes);
}

void ScanService::finalizeScanFailureOrFallback(const ProcessRunResult &runResult)
{
    const QString safeStdErr = JsonParser::sanitizeLogText(QString::fromUtf8(runResult.stdErr).trimmed());

    if (m_urlInfo.valid && m_urlInfo.isSingleVideo) {
        VideoItem fbItem = makeFallbackSingleVideoItem(m_urlInfo);
        ScanResult fallback;
        fallback.ok = true;
        fallback.usedSingleVideoFallback = true;
        fallback.resolvedChannelId = m_resolvedChannelId;
        if (m_currentRequest.skipDownloaded && !fbItem.id.isEmpty() && m_excludedIds.contains(fbItem.id)) {
            fallback.archivedVideos.append(fbItem);
            fallback.skippedArchivedCount = 1;
            fallback.totalInspectedCount = 1;
            fallback.userMessage = QStringLiteral("Video đơn trong đường dẫn này đã được tải trước đó.");
        } else {
            fallback.videos.append(fbItem);
            fallback.totalInspectedCount = 1;
            fallback.userMessage = QStringLiteral(
                "Quét kênh không thành công nhưng đường dẫn là video TikTok hợp lệ; đã thêm URL đơn vào danh sách.");
        }
        fallback.technicalDetail = safeStdErr;
        emit scanFinished(fallback);
        return;
    }

    ScanResult fail;
    fail.resolvedChannelId = m_resolvedChannelId;

    if (runResult.timedOut) {
        fail.errorCode = ScanErrorCode::TimedOut;
        fail.userMessage = QStringLiteral(
            "Quá thời gian chờ phản hồi từ TikTok / yt-dlp. Hãy kiểm tra kết nối mạng hoặc thử lại.");
        fail.technicalDetail = safeStdErr;
        emit scanFinished(fail);
        return;
    }

    if (runResult.outputTruncated) {
        fail.errorCode = ScanErrorCode::JsonParseError;
        fail.userMessage = QStringLiteral(
            "Dữ liệu trả về vượt quá giới hạn bộ đệm an toàn (32 MB). Hãy giảm số lượng video quét.");
        fail.technicalDetail = safeStdErr;
        emit scanFinished(fail);
        return;
    }

    fail.errorCode = ScanErrorCode::BackendExitError;
    fail.userMessage = buildUserFriendlyBackendError(
        safeStdErr, m_currentRequest.cookieBrowser, runResult.exitCode);
    fail.technicalDetail = safeStdErr;
    emit scanFinished(fail);
}

bool ScanService::isCookieFailure(const QString &stdErrText)
{
    if (stdErrText.isEmpty()) {
        return false;
    }
    const QString lower = stdErrText.toLower();
    return lower.contains(QLatin1String("cookie"))
           && (lower.contains(QLatin1String("could not copy"))
               || lower.contains(QLatin1String("permission denied"))
               || lower.contains(QLatin1String("database is locked"))
               || lower.contains(QLatin1String("failed to decrypt"))
               || lower.contains(QLatin1String("dpapi"))
               || lower.contains(QLatin1String("app-bound"))
               || lower.contains(QLatin1String("could not find"))
               || lower.contains(QLatin1String("cannot find"))
               || lower.contains(QLatin1String("profile")));
}

QString ScanService::buildUserFriendlyBackendError(const QString &stdErrText,
                                                   CookieBrowser cookieBrowser,
                                                   int exitCode)
{
    if (isCookieFailure(stdErrText)) {
        const QString browserName = cookieBrowserDisplayName(cookieBrowser);
        return QString(
            "Không thể truy cập cookies của trình duyệt %1 (cơ sở dữ liệu đang bị khóa, mã hóa App-Bound hoặc chưa có hồ sơ).\n"
            "Hướng xử lý: Hãy đóng hoàn toàn trình duyệt %1 rồi thử lại, chuyển sang Firefox, hoặc chọn 'Không dùng'.")
            .arg(browserName);
    }

    const QString lower = stdErrText.toLower();
    if (lower.contains(QLatin1String("private")) || lower.contains(QLatin1String("login required"))) {
        return QStringLiteral(
            "Video hoặc tài khoản này ở chế độ riêng tư / yêu cầu đăng nhập.\n"
            "Hướng xử lý: Chọn Cookies từ trình duyệt đã đăng nhập TikTok và thử quét lại.");
    }
    if (lower.contains(QLatin1String("404")) || lower.contains(QLatin1String("not exist"))
        || lower.contains(QLatin1String("unable to find"))) {
        return QStringLiteral(
            "Không tìm thấy video hoặc tài khoản TikTok tại đường dẫn đã nhập. Hãy kiểm tra lại URL hoặc Channel ID.");
    }
    if (lower.contains(QLatin1String("timed out")) || lower.contains(QLatin1String("connection"))
        || lower.contains(QLatin1String("network")) || lower.contains(QLatin1String("getaddrinfo"))) {
        return QStringLiteral(
            "Lỗi kết nối mạng khi liên hệ TikTok. Hãy kiểm tra kết nối Internet và thử lại.");
    }

    return QString(
        "yt-dlp kết thúc với mã lỗi %1 khi quét dữ liệu.\n"
        "Hướng xử lý: Kiểm tra lại đường dẫn TikTok, thử bật Cookies trình duyệt hoặc cập nhật yt-dlp.exe mới nhất.")
        .arg(exitCode);
}

VideoItem ScanService::makeFallbackSingleVideoItem(const TikTokUrlValidation &urlInfo)
{
    VideoItem item;
    item.id = urlInfo.extractedVideoId;
    item.webpageUrl = urlInfo.normalizedUrl;
    item.uploader = urlInfo.extractedHandle;
    item.title = item.id.isEmpty()
        ? QStringLiteral("Video TikTok đơn (chế độ dự phòng)")
        : QString("Video TikTok #%1 (chế độ dự phòng)").arg(item.id);
    item.selected = true;
    item.isFallbackSingleUrl = true;
    return item;
}
