#include "core/DownloadOptions.h"
#include "core/DownloadTask.h"
#include "infrastructure/FfmpegProcess.h"
#include "infrastructure/LogRotator.h"
#include "infrastructure/RuntimeLocator.h"
#include "infrastructure/YtDlpProcess.h"
#include "services/AudioProcessingService.h"
#include "services/DownloadQueueService.h"
#include "services/SettingsService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class Phase4Tests final : public QObject
{
    Q_OBJECT

private slots:
    void testAudioFilterGraphAndAmplitudes();
    void testAudioProbeStreamDetection();
    void testAudioServiceSuccessSwapWithFakeRunner();
    void testAudioServiceNoAudioPreservesOriginal();
    void testAudioServiceFfmpegMissingAndFailurePreservesOriginal();
    void testQueueWithAudioProcessingSuccessAndFailure();
    void testSettingsSaveLoadValidationAndNoSecrets();
    void testSettingsMigrationFromLegacyV1();
    void testLogRotationAndSensitiveRedaction();
    void testRealFfmpegNoiseAndSilentVideoIfAvailable();

private:
    static QString writeDummyFile(const QString &path, const QByteArray &content)
    {
        QFileInfo fi(path);
        QDir().mkpath(fi.absolutePath());
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(content);
            f.close();
        }
        return fi.absoluteFilePath();
    }

    static QByteArray readAllBytes(const QString &path)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            return {};
        }
        return f.readAll();
    }
};

void Phase4Tests::testAudioFilterGraphAndAmplitudes()
{
    // White, Pink, Brown & fallback to white
    QCOMPARE(AudioProcessingService::normalizeNoiseType("white"), QStringLiteral("white"));
    QCOMPARE(AudioProcessingService::normalizeNoiseType("PINK"), QStringLiteral("pink"));
    QCOMPARE(AudioProcessingService::normalizeNoiseType("Brown"), QStringLiteral("brown"));
    QCOMPARE(AudioProcessingService::normalizeNoiseType("invalid"), QStringLiteral("white"));

    // Amplitude 0.00 -> pass-through filter without noise generator
    const QString filterZero = AudioProcessingService::buildFilterComplex("white", 0.0);
    QCOMPARE(filterZero, QStringLiteral("[0:a]anull[aout]"));

    // Amplitude 0.03 and 0.15 (and clamping >0.15)
    const QString filterPink = AudioProcessingService::buildFilterComplex("pink", 0.03);
    QVERIFY(filterPink.contains("anoisesrc=color=pink:amplitude=0.0300"));
    QVERIFY(filterPink.contains("duration=first:dropout_transition=0:normalize=0"));

    const QString filterMax = AudioProcessingService::buildFilterComplex("brown", 0.85);
    QVERIFY(filterMax.contains("anoisesrc=color=brown:amplitude=0.1500"));

    // Verify stream copy video + AAC 128k CLI args
    const QStringList args = AudioProcessingService::buildNoiseMixArgs(
        "C:/in.mp4", "C:/out_tmp.mp4", "brown", 0.15);
    QVERIFY(args.contains("-c:v"));
    QCOMPARE(args.value(args.indexOf("-c:v") + 1), QStringLiteral("copy"));
    QVERIFY(args.contains("-c:a"));
    QCOMPARE(args.value(args.indexOf("-c:a") + 1), QStringLiteral("aac"));
    QVERIFY(args.contains("-b:a"));
    QCOMPARE(args.value(args.indexOf("-b:a") + 1), QStringLiteral("128k"));
}

void Phase4Tests::testAudioProbeStreamDetection()
{
    const QString withAudio =
        "Input #0, mov,mp4,m4a,3gp,3g2,mj2, from 'clip.mp4':\n"
        "  Stream #0:0[0x1](und): Video: h264 (High), yuv420p, 1080x1920, 30 fps\n"
        "  Stream #0:1[0x2](und): Audio: aac (LC), 44100 Hz, stereo, fltp, 128 kb/s\n";
    QVERIFY(AudioProcessingService::containsAudioStreamInProbeOutput(withAudio));

    const QString videoOnly =
        "Input #0, mov,mp4,m4a,3gp,3g2,mj2, from 'silent.mp4':\n"
        "  Stream #0:0[0x1](und): Video: h264 (High), yuv420p, 1080x1920, 30 fps\n";
    QVERIFY(!AudioProcessingService::containsAudioStreamInProbeOutput(videoOnly));
}

void Phase4Tests::testAudioServiceSuccessSwapWithFakeRunner()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString fakeFfmpeg = writeDummyFile(tempDir.filePath("ffmpeg.exe"), "MZ");
    const QString videoPath = writeDummyFile(tempDir.filePath("clip.mp4"), "ORIGINAL_VIDEO_BYTES");

    auto *fakeRunner = new FakeFfmpegRunner();
    int step = 0;
    fakeRunner->setHandler([&](const ProcessRunSpec &spec) {
        ++step;
        ProcessRunResult res;
        res.started = true;
        if (step == 1) {
            // Probe step (`ffmpeg -i <in>` exits 1 with stream info on stderr)
            res.exitCode = 1;
            res.stdErr = "  Stream #0:0: Video: h264\n  Stream #0:1: Audio: aac, 44100 Hz, stereo";
        } else {
            // Mix step: write processed bytes to temp output argument
            res.exitCode = 0;
            writeDummyFile(spec.arguments.last(), "MIXED_NOISE_AAC_BYTES");
        }
        return res;
    });

    AudioProcessingService service(fakeRunner);
    service.runtimeLocator().setFfmpegOverride(fakeFfmpeg);

    QSignalSpy spy(&service, &AudioProcessingService::finished);
    service.processVideoNoise(videoPath, "pink", 0.03);

    QVERIFY(spy.wait(2000));
    const auto result = spy.takeFirst().at(0).value<AudioProcessResult>();
    QVERIFY(result.ok);
    QCOMPARE(readAllBytes(videoPath), QByteArray("MIXED_NOISE_AAC_BYTES"));
    QVERIFY(!QFile::exists(videoPath + ".ttd_orig_bak"));
}

void Phase4Tests::testAudioServiceNoAudioPreservesOriginal()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString fakeFfmpeg = writeDummyFile(tempDir.filePath("ffmpeg.exe"), "MZ");
    const QByteArray origBytes = "SILENT_ORIGINAL_MP4_PAYLOAD";
    const QString videoPath = writeDummyFile(tempDir.filePath("silent_clip.mp4"), origBytes);

    auto *fakeRunner = new FakeFfmpegRunner();
    ProcessRunResult probeVideoOnly;
    probeVideoOnly.started = true;
    probeVideoOnly.exitCode = 1;
    probeVideoOnly.stdErr = "  Stream #0:0: Video: h264, 1080x1920";
    fakeRunner->enqueueResult(probeVideoOnly);

    AudioProcessingService service(fakeRunner);
    service.runtimeLocator().setFfmpegOverride(fakeFfmpeg);

    QSignalSpy spy(&service, &AudioProcessingService::finished);
    service.processVideoNoise(videoPath, "white", 0.05);

    QVERIFY(spy.wait(2000));
    const auto result = spy.takeFirst().at(0).value<AudioProcessResult>();
    QVERIFY(!result.ok);
    QCOMPARE(result.errorCode, AudioErrorCode::NoAudioStream);
    QVERIFY(result.originalFilePreserved);
    QCOMPARE(readAllBytes(videoPath), origBytes); // Exact byte preservation
}

void Phase4Tests::testAudioServiceFfmpegMissingAndFailurePreservesOriginal()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QByteArray origBytes = "UNTOUCHED_MP4_DATA_12345";
    const QString videoPath = writeDummyFile(tempDir.filePath("important.mp4"), origBytes);

    // Case 1: Missing FFmpeg binary
    {
        auto *fakeRunner = new FakeFfmpegRunner();
        AudioProcessingService service(fakeRunner);
        service.runtimeLocator().setFfmpegOverride(tempDir.filePath("missing_ffmpeg.exe"));

        QSignalSpy spy(&service, &AudioProcessingService::finished);
        service.processVideoNoise(videoPath, "brown", 0.10);
        QVERIFY(spy.wait(2000));
        const auto res = spy.takeFirst().at(0).value<AudioProcessResult>();
        QVERIFY(!res.ok);
        QCOMPARE(res.errorCode, AudioErrorCode::FfmpegNotFound);
        QCOMPARE(readAllBytes(videoPath), origBytes);
    }

    // Case 2: FFmpeg filter crash / corrupt 0-byte temp output
    {
        const QString fakeFfmpeg = writeDummyFile(tempDir.filePath("ffmpeg.exe"), "MZ");
        auto *fakeRunner = new FakeFfmpegRunner();
        int step = 0;
        fakeRunner->setHandler([&](const ProcessRunSpec &spec) {
            ++step;
            ProcessRunResult res;
            res.started = true;
            if (step == 1) {
                res.exitCode = 1;
                res.stdErr = "  Stream #0:1: Audio: aac";
            } else {
                // Create broken empty temp file and exit 1
                writeDummyFile(spec.arguments.last(), "");
                res.exitCode = 1;
                res.stdErr = "Error initializing complex filters";
            }
            return res;
        });

        AudioProcessingService service(fakeRunner);
        service.runtimeLocator().setFfmpegOverride(fakeFfmpeg);

        QSignalSpy spy(&service, &AudioProcessingService::finished);
        service.processVideoNoise(videoPath, "brown", 0.10);
        QVERIFY(spy.wait(2000));
        const auto res = spy.takeFirst().at(0).value<AudioProcessResult>();
        QVERIFY(!res.ok);
        QCOMPARE(res.errorCode, AudioErrorCode::FilterExecutionFailed);
        QCOMPARE(readAllBytes(videoPath), origBytes);
    }
}

void Phase4Tests::testQueueWithAudioProcessingSuccessAndFailure()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString outRoot = tempDir.filePath("QueueAudioOut");
    const QString fakeYtDlp = writeDummyFile(tempDir.filePath("yt-dlp.exe"), "MZ");
    const QString fakeFfmpeg = writeDummyFile(tempDir.filePath("ffmpeg.exe"), "MZ");

    auto *ytRunner = new FakeYtDlpRunner();
    auto *ffRunner = new FakeFfmpegRunner();

    ytRunner->setHandler([&](const ProcessRunSpec &spec) {
        const QString id = spec.arguments.last().section('/', -1);
        const QString outFile = QDir(outRoot).filePath(QString("20261120_Clip_%1.mp4").arg(id));
        writeDummyFile(outFile, "DOWNLOADED_RAW_MP4");

        ProcessRunResult res;
        res.started = true;
        res.exitCode = 0;
        res.simulatedStdOutLines = {
            QString("[download] Destination: %1").arg(QDir::toNativeSeparators(outFile)),
            "[download] 100% of 4.00MiB in 00:01 at 4.00MiB/s"
        };
        return res;
    });

    int ffCall = 0;
    ffRunner->setHandler([&](const ProcessRunSpec &spec) {
        ++ffCall;
        ProcessRunResult res;
        res.started = true;
        if (ffCall == 1) {
            // Task 1 probe -> has audio
            res.exitCode = 1;
            res.stdErr = "Stream #0:1: Audio: aac";
        } else if (ffCall == 2) {
            // Task 1 mix -> succeeds
            res.exitCode = 0;
            writeDummyFile(spec.arguments.last(), "PROCESSED_AUDIO_MP4");
        } else {
            // Task 2 probe -> NO audio!
            res.exitCode = 1;
            res.stdErr = "Stream #0:0: Video: h264";
        }
        return res;
    });

    DownloadQueueService queue(ytRunner, ffRunner);
    queue.runtimeLocator().setYtDlpOverride(fakeYtDlp);
    queue.runtimeLocator().setFfmpegOverride(fakeFfmpeg);

    DownloadOptions opts;
    opts.outputRoot = outRoot;
    opts.createChannelFolder = false;
    opts.audioNoiseEnabled = true;
    opts.noiseType = "pink";
    opts.noiseAmplitude = 0.03;

    DownloadTask t1;
    t1.rowIndex = 0;
    t1.video.id = "7400000000000000001";
    t1.video.title = "Clip có tiếng";
    t1.video.webpageUrl = "https://www.tiktok.com/@u/video/7400000000000000001";

    DownloadTask t2;
    t2.rowIndex = 1;
    t2.video.id = "7400000000000000002";
    t2.video.title = "Clip không tiếng";
    t2.video.webpageUrl = "https://www.tiktok.com/@u/video/7400000000000000002";

    QSignalSpy finishedSpy(&queue, &DownloadQueueService::queueFinished);
    QVERIFY(queue.startQueue({t1, t2}, opts));
    QVERIFY(finishedSpy.wait(3000));

    QCOMPARE(queue.tasks().at(0).state, DownloadState::Completed);
    QCOMPARE(readAllBytes(queue.tasks().at(0).finalOutputPath), QByteArray("PROCESSED_AUDIO_MP4"));

    // Task 2 failed audio check, but its downloaded MP4 is preserved intact!
    QCOMPARE(queue.tasks().at(1).state, DownloadState::Failed);
    QCOMPARE(readAllBytes(queue.tasks().at(1).finalOutputPath), QByteArray("DOWNLOADED_RAW_MP4"));
}

void Phase4Tests::testSettingsSaveLoadValidationAndNoSecrets()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString settingsPath = tempDir.filePath("config/settings.json");

    SettingsService svc(settingsPath);
    AppSettings s;
    s.outputRoot = tempDir.filePath("Thư mục Lưu");
    s.lastUrl = "https://www.tiktok.com/@viet_user";
    s.lastChannelId = "MS4wLjABAAAA_SEC";
    s.scanLimit = 9999;          // Should clamp to 500
    s.cookieBrowser = CookieBrowser::Firefox;
    s.audioNoiseEnabled = true;
    s.noiseType = "BROWN";       // Should normalize to "brown"
    s.noiseAmplitude = 0.99;     // Should clamp to 0.15
    s.darkMode = true;
    s.windowWidth = 640;         // Should clamp to >= 900
    s.windowHeight = 480;        // Should clamp to >= 600

    QVERIFY(svc.save(s));

    const QString rawJson = QString::fromUtf8(readAllBytes(settingsPath));
    QVERIFY(!rawJson.contains("sessionid"));
    QVERIFY(!rawJson.contains("cookie_data"));

    const SettingsLoadResult loaded = svc.load();
    QVERIFY(loaded.loadedFromDisk);
    QVERIFY(!loaded.migrated);
    QCOMPARE(loaded.settings.scanLimit, 500);
    QCOMPARE(loaded.settings.cookieBrowser, CookieBrowser::Firefox);
    QCOMPARE(loaded.settings.noiseType, QStringLiteral("brown"));
    QVERIFY(qAbs(loaded.settings.noiseAmplitude - 0.15) < 0.0001);
    QVERIFY(loaded.settings.darkMode);
    QCOMPARE(loaded.settings.windowWidth, 900);
    QCOMPARE(loaded.settings.windowHeight, 600);
}

void Phase4Tests::testSettingsMigrationFromLegacyV1()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString settingsPath = tempDir.filePath("legacy_settings.json");

    // Write legacy v1 snake_case JSON + forbidden cookie_data field
    QJsonObject v1;
    v1.insert("schemaVersion", 1);
    v1.insert("output_dir", "G:/LegacyTikTok");
    v1.insert("limit", 50);
    v1.insert("browser_cookie", "edge");
    v1.insert("add_noise", true);
    v1.insert("noise_color", "pink");
    v1.insert("noise_level", 45); // Integer slider 45 -> 0.045
    v1.insert("theme", "dark");
    v1.insert("cookie_data", "sessionid=SUPER_SECRET");
    writeDummyFile(settingsPath, QJsonDocument(v1).toJson());

    SettingsService svc(settingsPath);
    const SettingsLoadResult res = svc.load();
    QVERIFY(res.loadedFromDisk);
    QVERIFY(res.migrated);
    QCOMPARE(res.previousSchemaVersion, 1);
    QCOMPARE(res.settings.schemaVersion, AppSettings::kCurrentSchemaVersion);
    QCOMPARE(res.settings.scanLimit, 50);
    QCOMPARE(res.settings.cookieBrowser, CookieBrowser::Edge);
    QVERIFY(res.settings.audioNoiseEnabled);
    QCOMPARE(res.settings.noiseType, QStringLiteral("pink"));
    QVERIFY(qAbs(res.settings.noiseAmplitude - 0.045) < 0.0001);
    QVERIFY(res.settings.darkMode);

    // Re-saved migrated file must have stripped cookie_data
    const QString migratedDiskText = QString::fromUtf8(readAllBytes(settingsPath));
    QVERIFY(!migratedDiskText.contains("SUPER_SECRET"));
    QVERIFY(!migratedDiskText.contains("cookie_data"));
}

void Phase4Tests::testLogRotationAndSensitiveRedaction()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString logPath = tempDir.filePath("logs/app.log");

    // Small threshold (300 bytes), max 2 backups (.1 and .2)
    LogRotator rotator(logPath, 300, 2);
    for (int i = 0; i < 12; ++i) {
        QVERIFY(rotator.appendEntry(
            "INFO",
            QString("Dòng nhật ký thứ %1 kèm Cookie: sessionid=SECRET_%1; msToken=TOK_%1").arg(i)));
    }

    QVERIFY(QFileInfo::exists(logPath));
    QVERIFY(QFileInfo::exists(logPath + ".1"));
    QVERIFY(QFileInfo::exists(logPath + ".2"));
    QVERIFY(!QFileInfo::exists(logPath + ".3")); // Capped at maxBackups = 2

    const QString combinedLogs =
        QString::fromUtf8(readAllBytes(logPath))
        + QString::fromUtf8(readAllBytes(logPath + ".1"))
        + QString::fromUtf8(readAllBytes(logPath + ".2"));

    QVERIFY(!combinedLogs.contains("SECRET_"));
    QVERIFY(!combinedLogs.contains("TOK_"));
    QVERIFY(combinedLogs.contains("[REDACTED]"));
}

void Phase4Tests::testRealFfmpegNoiseAndSilentVideoIfAvailable()
{
    RuntimeLocator locator;
    const BinaryLocation ffLoc = locator.locateFfmpeg();
    if (!ffLoc.found) {
        QSKIP("ffmpeg.exe not present in environment; skipping live FFmpeg integration check.");
    }

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString withAudioMp4 = tempDir.filePath("real_with_audio.mp4");
    const QString silentMp4 = tempDir.filePath("real_silent.mp4");

    // Generate 0.4s synthetic H.264/MPEG4 + sine audio MP4
    {
        const int rc = QProcess::execute(ffLoc.executablePath, {
            "-hide_banner", "-loglevel", "error", "-y",
            "-f", "lavfi", "-i", "color=c=black:s=160x120:d=0.4",
            "-f", "lavfi", "-i", "sine=frequency=440:duration=0.4",
            "-c:v", "mpeg4", "-c:a", "aac", "-shortest",
            withAudioMp4
        });
        QCOMPARE(rc, 0);
        QVERIFY(QFileInfo(withAudioMp4).size() > 0);
    }

    // Generate 0.4s video-only silent MP4 (no audio stream)
    {
        const int rc = QProcess::execute(ffLoc.executablePath, {
            "-hide_banner", "-loglevel", "error", "-y",
            "-f", "lavfi", "-i", "color=c=blue:s=160x120:d=0.4",
            "-c:v", "mpeg4", "-an",
            silentMp4
        });
        QCOMPARE(rc, 0);
        QVERIFY(QFileInfo(silentMp4).size() > 0);
    }

    AudioProcessingService realAudioService;

    // 1. Mix Pink noise (0.03) onto video WITH audio -> succeeds and produces valid audio+video file
    {
        QSignalSpy spy(&realAudioService, &AudioProcessingService::finished);
        realAudioService.processVideoNoise(withAudioMp4, "pink", 0.03);
        QVERIFY(spy.wait(15000));
        const auto res = spy.takeFirst().at(0).value<AudioProcessResult>();
        QVERIFY2(res.ok, qPrintable(res.userMessage + " | " + res.technicalDetail));
        QVERIFY(QFileInfo(withAudioMp4).size() > 0);
    }

    // 2. Run on video WITHOUT audio -> fails gracefully with NoAudioStream and keeps exact original bytes
    {
        const QByteArray originalSilentBytes = readAllBytes(silentMp4);
        QSignalSpy spy(&realAudioService, &AudioProcessingService::finished);
        realAudioService.processVideoNoise(silentMp4, "white", 0.05);
        QVERIFY(spy.wait(15000));
        const auto res = spy.takeFirst().at(0).value<AudioProcessResult>();
        QVERIFY(!res.ok);
        QCOMPARE(res.errorCode, AudioErrorCode::NoAudioStream);
        QVERIFY(res.originalFilePreserved);
        QCOMPARE(readAllBytes(silentMp4), originalSilentBytes);
    }
}

QTEST_GUILESS_MAIN(Phase4Tests)
#include "tst_phase4.moc"
