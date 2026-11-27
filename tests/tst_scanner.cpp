#include "core/ScanTypes.h"
#include "infrastructure/JsonParser.h"
#include "infrastructure/RuntimeLocator.h"
#include "infrastructure/YtDlpProcess.h"
#include "services/ScanService.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

class ScannerTests final : public QObject
{
    Q_OBJECT

private slots:
    void testUrlValidationAndNormalization();
    void testChannelIdentifierValidation();
    void testCommandBuilderLimitsAndCookies();
    void testLogSanitization();
    void testJsonParserPlaylistAndDeduplication();
    void testJsonParserSingleVideoAndMissingFields();
    void testJsonParserMalformedAndEmpty();
    void testRuntimeLocatorOverride();
    void testScanServiceProfileResolveAndScan();
    void testScanServiceVideoUrlCrawlsChannelWhenLimitGreaterThanOne();
    void testSmartScanAutoExpandsPastArchivedVideos();
    void testSmartScanMultiBatchUntilChannelEnd();
    void testScanServiceManualChannelId();
    void testScanServiceSingleVideoFallback();
    void testScanServiceCookieErrorNotMasked();
    void testScanServiceStopCancellation();
    void testYtDlpProcessWrapperTimeoutAndOutput();

private:
    static QString createDummyExecutable(const QTemporaryDir &dir)
    {
        const QString filePath = dir.filePath("yt-dlp.exe");
        QFile f(filePath);
        if (f.open(QIODevice::WriteOnly)) {
            f.write("MZ_DUMMY");
            f.close();
        }
        return filePath;
    }
};

void ScannerTests::testUrlValidationAndNormalization()
{
    // Profile URL & @handle shorthand
    const auto handleRes = JsonParser::validateTikTokUrl("@khaby.lame");
    QVERIFY(handleRes.valid);
    QVERIFY(handleRes.isProfile);
    QVERIFY(!handleRes.isSingleVideo);
    QCOMPARE(handleRes.extractedHandle, QStringLiteral("khaby.lame"));
    QCOMPARE(handleRes.normalizedUrl, QStringLiteral("https://www.tiktok.com/@khaby.lame"));

    // Bare domain profile
    const auto bareProfile = JsonParser::validateTikTokUrl("www.tiktok.com/@creator_01/");
    QVERIFY(bareProfile.valid);
    QVERIFY(bareProfile.isProfile);
    QCOMPARE(bareProfile.extractedHandle, QStringLiteral("creator_01"));

    // Standard single video URL
    const auto singleVideo = JsonParser::validateTikTokUrl(
        "https://www.tiktok.com/@creator/video/7312345678901234567?is_from_webapp=1");
    QVERIFY(singleVideo.valid);
    QVERIFY(singleVideo.isSingleVideo);
    QVERIFY(!singleVideo.isProfile);
    QCOMPARE(singleVideo.extractedVideoId, QStringLiteral("7312345678901234567"));
    QCOMPARE(singleVideo.extractedHandle, QStringLiteral("creator"));

    // Short link (vt.tiktok.com)
    const auto shortVideo = JsonParser::validateTikTokUrl("https://vt.tiktok.com/ZS8abcXYZ/");
    QVERIFY(shortVideo.valid);
    QVERIFY(shortVideo.isSingleVideo);

    // Invalid inputs (empty, wrong domain, local file scheme, CLI flag injection)
    QVERIFY(!JsonParser::validateTikTokUrl("   ").valid);
    QVERIFY(!JsonParser::validateTikTokUrl("https://www.youtube.com/watch?v=12345").valid);
    QVERIFY(!JsonParser::validateTikTokUrl("file:///C:/Windows/System32/cmd.exe").valid);
    QVERIFY(!JsonParser::validateTikTokUrl("--exec calc.exe").valid);
    QVERIFY(!JsonParser::validateTikTokUrl("https://www.tiktok.com/").valid);
}

void ScannerTests::testChannelIdentifierValidation()
{
    QVERIFY(JsonParser::isValidChannelIdentifier("MS4wLjABAAAAv7iSuuXDJGDvJkmH_vz1qkDZYo1apxgzaxdBSeIuPiM"));
    QVERIFY(JsonParser::isValidChannelIdentifier("@valid_user.name-01"));
    QVERIFY(!JsonParser::isValidChannelIdentifier(""));
    QVERIFY(!JsonParser::isValidChannelIdentifier("-o malicious"));
    QVERIFY(!JsonParser::isValidChannelIdentifier("bad space id"));
    QVERIFY(!JsonParser::isValidChannelIdentifier("https://tiktok.com/@user"));
}

void ScannerTests::testCommandBuilderLimitsAndCookies()
{
    // Limit clamping: 1, 20, 500 and out-of-range bounds
    const QStringList argsMin = ScanService::buildDumpJsonArgs("https://www.tiktok.com/@u", 0, CookieBrowser::None);
    QVERIFY(argsMin.contains("1:1"));
    QVERIFY(!argsMin.contains("--cookies-from-browser"));
    QCOMPARE(argsMin.at(argsMin.size() - 2), QStringLiteral("--"));
    QCOMPARE(argsMin.last(), QStringLiteral("https://www.tiktok.com/@u"));

    const QStringList args20 = ScanService::buildDumpJsonArgs("tiktokuser:SEC123", 20, CookieBrowser::Chrome);
    QVERIFY(args20.contains("1:20"));
    const qsizetype cookieIdx = args20.indexOf("--cookies-from-browser");
    QVERIFY(cookieIdx >= 0);
    QCOMPARE(args20.value(cookieIdx + 1), QStringLiteral("chrome"));

    const QStringList argsMax = ScanService::buildDumpJsonArgs("tiktokuser:SEC123", 999, CookieBrowser::Firefox);
    QVERIFY(argsMax.contains("1:500"));
    QVERIFY(argsMax.contains("firefox"));

    const QStringList resolveArgs = ScanService::buildResolveChannelArgs("https://www.tiktok.com/@u", CookieBrowser::Edge);
    QVERIFY(resolveArgs.contains("--print"));
    QVERIFY(resolveArgs.contains("channel_id"));
    QVERIFY(resolveArgs.contains("edge"));
}

void ScannerTests::testLogSanitization()
{
    const QString sensitive =
        "HTTP Header Cookie: sessionid=abcdef123456; sid_tt=998877\n"
        "Authorization: Bearer eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9\n"
        "url param msToken=SECRET_TOKEN_XYZ&foo=bar";
    const QString clean = JsonParser::sanitizeLogText(sensitive);

    QVERIFY(!clean.contains("abcdef123456"));
    QVERIFY(!clean.contains("998877"));
    QVERIFY(!clean.contains("eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9"));
    QVERIFY(!clean.contains("SECRET_TOKEN_XYZ"));
    QVERIFY(clean.contains("[REDACTED]"));
}

void ScannerTests::testJsonParserPlaylistAndDeduplication()
{
    const QByteArray payload = R"JSON({
        "_type": "playlist",
        "id": "MS4wLjABAAAA_CHANNEL_XYZ",
        "channel_id": "MS4wLjABAAAA_CHANNEL_XYZ",
        "uploader": "demo_creator",
        "entries": [
            {
                "id": "7300000000000000001",
                "title": "Video tiếng Việt số 1",
                "url": "https://www.tiktok.com/@demo_creator/video/7300000000000000001",
                "upload_date": "20261020",
                "duration": 15
            },
            {
                "id": "7300000000000000001",
                "title": "Bản trùng theo ID",
                "url": "https://www.tiktok.com/@demo_creator/video/7300000000000000001?from=webapp"
            },
            {
                "title": "Bản trùng theo URL canonical",
                "webpage_url": "https://tiktok.com/@demo_creator/video/7300000000000000001/"
            },
            {
                "id": "7300000000000000002",
                "title": "Video tiếng Việt số 2",
                "url": "https://www.tiktok.com/@demo_creator/video/7300000000000000002",
                "duration": 42.6
            }
        ]
    })JSON";

    const JsonScanParseResult res = JsonParser::parseScanJson(payload, 20);
    QVERIFY(res.ok);
    QCOMPARE(res.channelId, QStringLiteral("MS4wLjABAAAA_CHANNEL_XYZ"));
    QCOMPARE(res.uploader, QStringLiteral("demo_creator"));
    QCOMPARE(res.videos.size(), 2);
    QCOMPARE(res.skippedDuplicates, 2);
    QCOMPARE(res.videos[0].id, QStringLiteral("7300000000000000001"));
    QCOMPARE(res.videos[0].uploadDate, QStringLiteral("20261020"));
    QCOMPARE(res.videos[1].durationSeconds, 43);
}

void ScannerTests::testJsonParserSingleVideoAndMissingFields()
{
    // Single video JSON without "entries", missing title -> falls back to description
    const QByteArray singleJson = R"JSON({
        "id": "7355555555555555555",
        "description": "Dòng mô tả đầu tiên\nDòng thứ hai",
        "webpage_url": "https://www.tiktok.com/@solo/video/7355555555555555555",
        "uploader_id": "solo",
        "channel_id": "SEC_SOLO_01"
    })JSON";

    const JsonScanParseResult singleRes = JsonParser::parseScanJson(singleJson, 20);
    QVERIFY(singleRes.ok);
    QCOMPARE(singleRes.videos.size(), 1);
    QCOMPARE(singleRes.videos[0].title, QStringLiteral("Dòng mô tả đầu tiên"));
    QCOMPARE(singleRes.channelId, QStringLiteral("SEC_SOLO_01"));

    // Playlist with null entry, empty object, and entry missing URL + title (synthesized from numeric ID)
    const QByteArray partialJson = R"JSON({
        "_type": "playlist",
        "uploader": "synth_user",
        "entries": [
            null,
            {},
            {
                "id": "7366666666666666666"
            }
        ]
    })JSON";

    const JsonScanParseResult partialRes = JsonParser::parseScanJson(partialJson, 20);
    QVERIFY(partialRes.ok);
    QCOMPARE(partialRes.videos.size(), 1);
    QCOMPARE(partialRes.skippedInvalidEntries, 2);
    QCOMPARE(partialRes.videos[0].webpageUrl,
             QStringLiteral("https://www.tiktok.com/@synth_user/video/7366666666666666666"));
    QVERIFY(partialRes.videos[0].title.contains("7366666666666666666"));
}

void ScannerTests::testJsonParserMalformedAndEmpty()
{
    QVERIFY(!JsonParser::parseScanJson(QByteArray()).ok);
    QVERIFY(!JsonParser::parseScanJson("   ").ok);
    QVERIFY(!JsonParser::parseScanJson("{not valid json").ok);

    // Leading non-JSON line on stdout followed by valid JSON object should recover cleanly
    const QByteArray noisyStdout =
        "WARNING: extractor notice\n"
        "{\"id\":\"7377777777777777777\",\"title\":\"Recovered\",\"url\":\"https://www.tiktok.com/@a/video/7377777777777777777\"}";
    const JsonScanParseResult recovered = JsonParser::parseScanJson(noisyStdout, 10);
    QVERIFY(recovered.ok);
    QCOMPARE(recovered.videos.size(), 1);
    QCOMPARE(recovered.videos[0].title, QStringLiteral("Recovered"));
}

void ScannerTests::testRuntimeLocatorOverride()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    RuntimeLocator locator;
    locator.setYtDlpOverride(tempDir.filePath("missing_yt_dlp.exe"));
    QVERIFY(!locator.locateYtDlp().found);

    const QString dummyExe = createDummyExecutable(tempDir);
    locator.setYtDlpOverride(dummyExe);
    const BinaryLocation found = locator.locateYtDlp();
    QVERIFY(found.found);
    QCOMPARE(found.executablePath, QFileInfo(dummyExe).absoluteFilePath());
}

void ScannerTests::testScanServiceProfileResolveAndScan()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    auto *fakeRunner = new FakeYtDlpRunner();
    ScanService service(fakeRunner);
    service.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    // Step 1: Channel ID resolve response
    ProcessRunResult resolveRes;
    resolveRes.started = true;
    resolveRes.exitCode = 0;
    resolveRes.stdOut = "MS4wLjABAAAA_RESOLVED_99\n";
    fakeRunner->enqueueResult(resolveRes);

    // Step 2: Flat-playlist JSON response
    ProcessRunResult dumpRes;
    dumpRes.started = true;
    dumpRes.exitCode = 0;
    dumpRes.stdOut = R"JSON({
        "_type": "playlist",
        "uploader": "viet_channel",
        "entries": [
            {"id": "7380000000000000001", "title": "Clip 1", "url": "https://www.tiktok.com/@viet_channel/video/7380000000000000001"},
            {"id": "7380000000000000002", "title": "Clip 2", "url": "https://www.tiktok.com/@viet_channel/video/7380000000000000002"}
        ]
    })JSON";
    fakeRunner->enqueueResult(dumpRes);

    QSignalSpy resolvedSpy(&service, &ScanService::channelIdResolved);
    QSignalSpy finishedSpy(&service, &ScanService::scanFinished);

    ScanRequest req;
    req.rawUrl = "https://www.tiktok.com/@viet_channel";
    req.maxVideos = 20;
    req.cookieBrowser = CookieBrowser::Edge;
    service.startScan(req);

    QVERIFY(finishedSpy.wait(2000));
    QCOMPARE(resolvedSpy.count(), 1);
    QCOMPARE(resolvedSpy.takeFirst().at(0).toString(), QStringLiteral("MS4wLjABAAAA_RESOLVED_99"));

    const auto result = finishedSpy.takeFirst().at(0).value<ScanResult>();
    QVERIFY(result.ok);
    QVERIFY(!result.usedSingleVideoFallback);
    QCOMPARE(result.videos.size(), 2);
    QCOMPARE(result.resolvedChannelId, QStringLiteral("MS4wLjABAAAA_RESOLVED_99"));
    QCOMPARE(fakeRunner->recordedSpecs().size(), 2);
    QCOMPARE(fakeRunner->recordedSpecs().at(1).arguments.last(),
             QStringLiteral("tiktokuser:MS4wLjABAAAA_RESOLVED_99"));
}

void ScannerTests::testScanServiceVideoUrlCrawlsChannelWhenLimitGreaterThanOne()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    auto *fakeRunner = new FakeYtDlpRunner();
    ScanService service(fakeRunner);
    service.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    // Step 1: Resolve channel_id from pasted single video URL
    ProcessRunResult resolveRes;
    resolveRes.started = true;
    resolveRes.exitCode = 0;
    resolveRes.stdOut = "MS4wLjABAAAA_FROM_VIDEO_URL\n";
    fakeRunner->enqueueResult(resolveRes);

    // Step 2: Crawl channel playlist 1:20
    ProcessRunResult dumpRes;
    dumpRes.started = true;
    dumpRes.exitCode = 0;
    dumpRes.stdOut = R"JSON({
        "_type": "playlist",
        "uploader": "dopamine3000",
        "entries": [
            {"id": "7710000000000000001", "title": "Tập 1...", "description": "Tập 1 đầy đủ không cắt", "timestamp": 1760000000, "url": "https://www.tiktok.com/@MS4wLjABAAAA_FROM_VIDEO_URL/video/7710000000000000001"},
            {"id": "7710000000000000002", "title": "Tập 2", "timestamp": 1760086400, "url": "https://www.tiktok.com/@MS4wLjABAAAA_FROM_VIDEO_URL/video/7710000000000000002"}
        ]
    })JSON";
    fakeRunner->enqueueResult(dumpRes);

    QSignalSpy finishedSpy(&service, &ScanService::scanFinished);

    ScanRequest req;
    req.rawUrl = "https://www.tiktok.com/@dopamine3000/video/7710000000000000001";
    req.maxVideos = 20;
    service.startScan(req);

    QVERIFY(finishedSpy.wait(2000));
    const auto result = finishedSpy.takeFirst().at(0).value<ScanResult>();
    QVERIFY(result.ok);
    QCOMPARE(result.videos.size(), 2);
    QCOMPARE(result.videos[0].title, QStringLiteral("Tập 1 đầy đủ không cắt"));
    QCOMPARE(result.videos[0].webpageUrl,
             QStringLiteral("https://www.tiktok.com/@dopamine3000/video/7710000000000000001"));
    QVERIFY(!result.videos[0].uploadDate.isEmpty());
}

void ScannerTests::testSmartScanAutoExpandsPastArchivedVideos()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    auto *fakeRunner = new FakeYtDlpRunner();
    ScanService service(fakeRunner);
    service.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    // Pre-populate 20 already-downloaded IDs (#1..#20), user requests maxVideos = 20 new items
    QSet<QString> archived;
    for (int i = 1; i <= 20; ++i) {
        archived.insert(QString("7800000000000000%1").arg(i, 3, 10, QLatin1Char('0')));
    }

    fakeRunner->setHandler([&](const ProcessRunSpec &spec) {
        ProcessRunResult res;
        res.started = true;
        res.exitCode = 0;

        // Channel has 45 total videos (#1..#45); parse requested 1:end window
        const qsizetype piIdx = spec.arguments.indexOf("--playlist-items");
        const QString rangeStr = spec.arguments.value(piIdx + 1);
        const int startIdx = rangeStr.section(':', 0, 0).toInt();
        const int endIdx = qMin(45, rangeStr.section(':', 1, 1).toInt());

        QStringList entryJsonList;
        for (int i = startIdx; i <= endIdx; ++i) {
            const QString vid = QString("7800000000000000%1").arg(i, 3, 10, QLatin1Char('0'));
            entryJsonList.append(QString(
                R"({"id":"%1","title":"Clip %2","url":"https://www.tiktok.com/@smart/video/%1"})")
                                     .arg(vid)
                                     .arg(i));
        }

        res.stdOut = QString(R"({"_type":"playlist","uploader":"smart","entries":[%1]})")
                         .arg(entryJsonList.join(','))
                         .toUtf8();
        return res;
    });

    QSignalSpy finishedSpy(&service, &ScanService::scanFinished);

    ScanRequest req;
    req.manualChannelId = "MS4wLjABAAAA_SMART_20";
    req.maxVideos = 20;
    req.skipDownloaded = true;
    req.excludedVideoIds = archived;
    service.startScan(req);

    QVERIFY(finishedSpy.wait(2000));
    const auto result = finishedSpy.takeFirst().at(0).value<ScanResult>();
    QVERIFY(result.ok);
    // Automatically skipped #1..#20 and returned exact 20 brand-new videos (#21..#40) in ONE smart pass!
    QCOMPARE(fakeRunner->recordedSpecs().size(), 1);
    QCOMPARE(result.skippedArchivedCount, 20);
    QCOMPARE(result.videos.size(), 20);
    QCOMPARE(result.videos.first().id, QStringLiteral("7800000000000000021"));
    QCOMPARE(result.videos.last().id, QStringLiteral("7800000000000000040"));
}

void ScannerTests::testSmartScanMultiBatchUntilChannelEnd()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    auto *fakeRunner = new FakeYtDlpRunner();
    ScanService service(fakeRunner);
    service.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    // Simulate large shared archive (>100 IDs): #1..#120 are archived, channel has 123 total videos (#121..#123 are new)
    QSet<QString> archived;
    for (int i = 1; i <= 120; ++i) {
        archived.insert(QString("7900000000000000%1").arg(i, 3, 10, QLatin1Char('0')));
    }

    fakeRunner->setHandler([&](const ProcessRunSpec &spec) {
        ProcessRunResult res;
        res.started = true;
        res.exitCode = 0;

        const qsizetype piIdx = spec.arguments.indexOf("--playlist-items");
        const QString rangeStr = spec.arguments.value(piIdx + 1);
        const int startIdx = rangeStr.section(':', 0, 0).toInt();
        const int endIdx = qMin(123, rangeStr.section(':', 1, 1).toInt());

        QStringList entryJsonList;
        for (int i = startIdx; i <= endIdx; ++i) {
            const QString vid = QString("7900000000000000%1").arg(i, 3, 10, QLatin1Char('0'));
            entryJsonList.append(QString(
                R"({"id":"%1","title":"Deep Clip %2","url":"https://www.tiktok.com/@deep/video/%1"})")
                                     .arg(vid)
                                     .arg(i));
        }

        res.stdOut = QString(R"({"_type":"playlist","uploader":"deep","entries":[%1]})")
                         .arg(entryJsonList.join(','))
                         .toUtf8();
        return res;
    });

    QSignalSpy finishedSpy(&service, &ScanService::scanFinished);

    ScanRequest req;
    req.manualChannelId = "MS4wLjABAAAA_DEEP_CHANNEL";
    req.maxVideos = 20;
    req.skipDownloaded = true;
    req.excludedVideoIds = archived;
    service.startScan(req);

    QVERIFY(finishedSpy.wait(2000));
    const auto result = finishedSpy.takeFirst().at(0).value<ScanResult>();
    QVERIFY(result.ok);
    // Batch 1 (1:100) found 0 new -> automatically expanded to Batch 2 (101:300) -> hit channel end at 123 and returned #121..#123!
    QCOMPARE(fakeRunner->recordedSpecs().size(), 2);
    QVERIFY(result.reachedChannelEnd);
    QCOMPARE(result.skippedArchivedCount, 120);
    QCOMPARE(result.videos.size(), 3);
    QCOMPARE(result.videos.at(0).id, QStringLiteral("7900000000000000121"));
    QCOMPARE(result.videos.at(2).id, QStringLiteral("7900000000000000123"));
}

void ScannerTests::testScanServiceManualChannelId()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    auto *fakeRunner = new FakeYtDlpRunner();
    ScanService service(fakeRunner);
    service.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    ProcessRunResult dumpRes;
    dumpRes.started = true;
    dumpRes.exitCode = 0;
    dumpRes.stdOut = R"JSON({
        "_type": "playlist",
        "entries": [
            {"id": "7381111111111111111", "title": "Manual Channel Clip", "url": "https://www.tiktok.com/@m/video/7381111111111111111"}
        ]
    })JSON";
    fakeRunner->enqueueResult(dumpRes);

    QSignalSpy finishedSpy(&service, &ScanService::scanFinished);

    ScanRequest req;
    req.manualChannelId = "MS4wLjABAAAA_MANUAL_ID";
    req.maxVideos = 500;
    service.startScan(req);

    QVERIFY(finishedSpy.wait(2000));
    QCOMPARE(fakeRunner->recordedSpecs().size(), 1); // Skips --print channel_id
    QVERIFY(fakeRunner->recordedSpecs().first().arguments.contains("1:500"));
    QCOMPARE(fakeRunner->recordedSpecs().first().arguments.last(),
             QStringLiteral("tiktokuser:MS4wLjABAAAA_MANUAL_ID"));

    const auto result = finishedSpy.takeFirst().at(0).value<ScanResult>();
    QVERIFY(result.ok);
    QCOMPARE(result.videos.size(), 1);
}

void ScannerTests::testScanServiceSingleVideoFallback()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    auto *fakeRunner = new FakeYtDlpRunner();
    ScanService service(fakeRunner);
    service.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    ProcessRunResult failRes;
    failRes.started = true;
    failRes.exitCode = 1;
    failRes.stdErr = "ERROR: [TikTok] Unable to extract webpage video data";
    fakeRunner->enqueueResult(failRes);

    QSignalSpy finishedSpy(&service, &ScanService::scanFinished);

    ScanRequest req;
    req.rawUrl = "https://www.tiktok.com/@fallback_user/video/7399999999999999999";
    req.manualChannelId = "MS4wLjABAAAA_BROKEN_CHANNEL";
    service.startScan(req);

    QVERIFY(finishedSpy.wait(2000));
    const auto result = finishedSpy.takeFirst().at(0).value<ScanResult>();
    QVERIFY(result.ok);
    QVERIFY(result.usedSingleVideoFallback);
    QCOMPARE(result.videos.size(), 1);
    QCOMPARE(result.videos[0].id, QStringLiteral("7399999999999999999"));
    QCOMPARE(result.videos[0].webpageUrl,
             QStringLiteral("https://www.tiktok.com/@fallback_user/video/7399999999999999999"));
    QVERIFY(result.videos[0].isFallbackSingleUrl);
}

void ScannerTests::testScanServiceCookieErrorNotMasked()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    auto *fakeRunner = new FakeYtDlpRunner();
    ScanService service(fakeRunner);
    service.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    ProcessRunResult cookieFail;
    cookieFail.started = true;
    cookieFail.exitCode = 1;
    cookieFail.stdErr = "ERROR: Could not copy Chrome cookie database. Permission denied.";
    fakeRunner->enqueueResult(cookieFail);

    QSignalSpy finishedSpy(&service, &ScanService::scanFinished);

    ScanRequest req;
    req.rawUrl = "https://www.tiktok.com/@user/video/7399999999999999999";
    req.cookieBrowser = CookieBrowser::Chrome;
    service.startScan(req);

    QVERIFY(finishedSpy.wait(2000));
    const auto result = finishedSpy.takeFirst().at(0).value<ScanResult>();
    QVERIFY(!result.ok);
    QCOMPARE(result.errorCode, ScanErrorCode::CookieAccessError);
    QVERIFY(result.userMessage.contains("Google Chrome"));
}

void ScannerTests::testScanServiceStopCancellation()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    auto *fakeRunner = new FakeYtDlpRunner();
    fakeRunner->setSimulatedDelayMs(800);

    ScanService service(fakeRunner);
    service.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    QSignalSpy finishedSpy(&service, &ScanService::scanFinished);

    ScanRequest req;
    req.rawUrl = "https://www.tiktok.com/@slow_channel";
    service.startScan(req);
    QVERIFY(service.isBusy());

    QTimer::singleShot(40, &service, &ScanService::cancel);

    QVERIFY(finishedSpy.wait(2000));
    const auto result = finishedSpy.takeFirst().at(0).value<ScanResult>();
    QVERIFY(!result.ok);
    QCOMPARE(result.errorCode, ScanErrorCode::Cancelled);
    QVERIFY(!service.isBusy());
}

void ScannerTests::testYtDlpProcessWrapperTimeoutAndOutput()
{
    // 1. Missing binary reports started == false without hanging
    {
        YtDlpProcess proc;
        QSignalSpy spy(&proc, &IYtDlpRunner::finished);
        ProcessRunSpec spec;
        spec.executable = "Z:/non_existent_folder_12345/missing_binary.exe";
        spec.timeoutMs = 2000;
        proc.start(spec);
        QVERIFY(spy.wait(2000));
        const auto res = spy.takeFirst().at(0).value<ProcessRunResult>();
        QVERIFY(!res.started);
    }

#ifdef _WIN32
    // 2. Real stdout capture with cmd.exe
    const QString cmdExe = QStandardPaths::findExecutable("cmd");
    if (!cmdExe.isEmpty()) {
        YtDlpProcess proc;
        QSignalSpy spy(&proc, &IYtDlpRunner::finished);
        ProcessRunSpec spec;
        spec.executable = cmdExe;
        spec.arguments = {"/C", "echo SCANNER_OK"};
        spec.timeoutMs = 5000;
        proc.start(spec);
        QVERIFY(spy.wait(3000));
        const auto res = spy.takeFirst().at(0).value<ProcessRunResult>();
        QVERIFY(res.started);
        QCOMPARE(res.exitCode, 0);
        QVERIFY(QString::fromUtf8(res.stdOut).contains("SCANNER_OK"));
    }

    // 3. Real timeout handling and real cancel() with ping loopback
    const QString pingExe = QStandardPaths::findExecutable("ping");
    if (!pingExe.isEmpty()) {
        {
            YtDlpProcess proc;
            QSignalSpy spy(&proc, &IYtDlpRunner::finished);
            ProcessRunSpec spec;
            spec.executable = pingExe;
            spec.arguments = {"-n", "10", "127.0.0.1"};
            spec.timeoutMs = 250;
            proc.start(spec);
            QVERIFY(spy.wait(4000));
            const auto res = spy.takeFirst().at(0).value<ProcessRunResult>();
            QVERIFY(res.timedOut);
        }
        {
            YtDlpProcess proc;
            QSignalSpy spy(&proc, &IYtDlpRunner::finished);
            ProcessRunSpec spec;
            spec.executable = pingExe;
            spec.arguments = {"-n", "10", "127.0.0.1"};
            spec.timeoutMs = 10000;
            proc.start(spec);
            QTimer::singleShot(80, &proc, &YtDlpProcess::cancel);
            QVERIFY(spy.wait(4000));
            const auto res = spy.takeFirst().at(0).value<ProcessRunResult>();
            QVERIFY(res.cancelled);
            QVERIFY(!proc.isRunning());
        }
    }
#else
    // 2. Real stdout capture on POSIX (Linux / macOS)
    const QString echoBin = QStandardPaths::findExecutable("echo");
    if (!echoBin.isEmpty()) {
        YtDlpProcess proc;
        QSignalSpy spy(&proc, &IYtDlpRunner::finished);
        ProcessRunSpec spec;
        spec.executable = echoBin;
        spec.arguments = {"SCANNER_POSIX_OK"};
        spec.timeoutMs = 5000;
        proc.start(spec);
        QVERIFY(spy.wait(3000));
        const auto res = spy.takeFirst().at(0).value<ProcessRunResult>();
        QVERIFY(res.started);
        QCOMPARE(res.exitCode, 0);
        QVERIFY(QString::fromUtf8(res.stdOut).contains("SCANNER_POSIX_OK"));
    }

    // 3. Real timeout and cancel() handling with sleep on POSIX
    const QString sleepBin = QStandardPaths::findExecutable("sleep");
    if (!sleepBin.isEmpty()) {
        {
            YtDlpProcess proc;
            QSignalSpy spy(&proc, &IYtDlpRunner::finished);
            ProcessRunSpec spec;
            spec.executable = sleepBin;
            spec.arguments = {"10"};
            spec.timeoutMs = 250;
            proc.start(spec);
            QVERIFY(spy.wait(4000));
            const auto res = spy.takeFirst().at(0).value<ProcessRunResult>();
            QVERIFY(res.timedOut);
        }
        {
            YtDlpProcess proc;
            QSignalSpy spy(&proc, &IYtDlpRunner::finished);
            ProcessRunSpec spec;
            spec.executable = sleepBin;
            spec.arguments = {"10"};
            spec.timeoutMs = 10000;
            proc.start(spec);
            QTimer::singleShot(80, &proc, &YtDlpProcess::cancel);
            QVERIFY(spy.wait(4000));
            const auto res = spy.takeFirst().at(0).value<ProcessRunResult>();
            QVERIFY(res.cancelled);
            QVERIFY(!proc.isRunning());
        }
    }
#endif
}

QTEST_GUILESS_MAIN(ScannerTests)
#include "tst_scanner.moc"
