#pragma once

#include "core/ScanTypes.h"
#include "infrastructure/RuntimeLocator.h"
#include "infrastructure/YtDlpProcess.h"

#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

class ScanService final : public QObject
{
    Q_OBJECT
public:
    static constexpr int kMaxDeepScanDepth = 1000;

    explicit ScanService(IYtDlpRunner *customRunner = nullptr,
                         QObject *parent = nullptr);

    RuntimeLocator &runtimeLocator();
    const RuntimeLocator &runtimeLocator() const;

    bool isBusy() const;
    QString cachedYtDlpVersion() const;

    void checkYtDlpVersion(int timeoutMs = 8000);
    void resolveChannelIdOnly(const QString &rawUrl,
                              CookieBrowser cookieBrowser = CookieBrowser::None,
                              int timeoutMs = 25000);
    void startScan(const ScanRequest &request);
    void cancel();

    static QStringList buildResolveChannelArgs(const QString &targetUrl,
                                               CookieBrowser cookieBrowser);
    static QStringList buildDumpJsonArgs(const QString &targetSpec,
                                         int maxVideos,
                                         CookieBrowser cookieBrowser);
    static QStringList buildDumpJsonRangeArgs(const QString &targetSpec,
                                              int startIndex,
                                              int endIndex,
                                              CookieBrowser cookieBrowser);

signals:
    void progressMessage(const QString &message);
    void ytDlpVersionChecked(bool ok, const QString &versionOrError, const QString &binaryPath);
    void channelIdResolved(const QString &channelId);
    void channelResolveFailed(const QString &errorMessage);
    void scanFinished(const ScanResult &result);

private slots:
    void onRunnerFinished(const ProcessRunResult &runResult);

private:
    enum class ActiveStep {
        Idle,
        VersionCheck,
        StandaloneChannelResolve,
        ScanResolveChannel,
        ScanDumpJson,
        ScanRetryFallbackTarget
    };

    int computeInitialWindowEnd() const;
    void refreshExcludedIdsForChannel(const QString &uploader);
    void runDumpJsonRangeStep(const QString &targetSpec,
                              int startIndex,
                              int endIndex,
                              ActiveStep step);
    void handleBatchJsonResult(const ProcessRunResult &runResult);
    void emitCompletedSmartScan(bool reachedEnd);
    void finalizeScanFailureOrFallback(const ProcessRunResult &runResult);

    static bool isCookieFailure(const QString &stdErrText);
    static QString buildUserFriendlyBackendError(const QString &stdErrText,
                                                 CookieBrowser cookieBrowser,
                                                 int exitCode);
    static VideoItem makeFallbackSingleVideoItem(const TikTokUrlValidation &urlInfo);

    RuntimeLocator m_locator;
    IYtDlpRunner *m_runner{};

    ActiveStep m_step{ActiveStep::Idle};
    QString m_activeBinaryPath;
    QString m_cachedVersion;

    ScanRequest m_currentRequest;
    TikTokUrlValidation m_urlInfo;
    QString m_resolvedChannelId;
    QString m_detectedUploader;
    QString m_primaryTarget;
    QString m_secondaryTarget;

    // Adaptive Smart Deep-Scan state
    bool m_isSingleItemDirectScan{false};
    int m_sliceStart{1};
    int m_sliceEnd{20};
    int m_skippedDuplicatesTotal{0};
    int m_totalInspectedCount{0};
    QSet<QString> m_excludedIds;
    QSet<QString> m_seenIdsAcrossBatches;
    QSet<QString> m_seenUrlsAcrossBatches;
    QList<VideoItem> m_collectedNewVideos;
    QList<VideoItem> m_collectedArchivedVideos;
};
