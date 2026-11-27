#include "infrastructure/EmbeddedRuntimeExtractor.h"
#include "infrastructure/RuntimeLocator.h"
#include "services/SettingsService.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

class Phase5Tests final : public QObject
{
    Q_OBJECT

private slots:
    void testEmbeddedLicenseNoticesResource();
    void testManifestParsingValidation();
    void testFirstRunAtomicExtractionAndReuse();
    void testCorruptExtractedHelperDetectedAndRepaired();
    void testTamperedPayloadHashMismatchPreservesExistingHelper();
    void testCustomHelperSettingsPersistence();

private:
    static QString writeFileBytes(const QString &path, const QByteArray &data)
    {
        QFileInfo fi(path);
        QDir().mkpath(fi.absolutePath());
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(data);
            f.close();
        }
        return fi.absoluteFilePath();
    }

    static QByteArray readFileBytes(const QString &path)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            return {};
        }
        return f.readAll();
    }

    static QString sha256Hex(const QByteArray &data)
    {
        return QString::fromLatin1(
            QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()).toLower();
    }
};

void Phase5Tests::testEmbeddedLicenseNoticesResource()
{
    // Initializes generated QRC inside static library TikTokDownloaderCore
    Q_INIT_RESOURCE(app_embedded);

    const QString notices = EmbeddedRuntimeExtractor::readEmbeddedLicenseNotices();
    QVERIFY(!notices.isEmpty());
    QVERIFY(notices.contains("Qt 6 Toolkit"));
    QVERIFY(notices.contains("LGPL"));
    QVERIFY(notices.contains("yt-dlp"));
    QVERIFY(notices.contains("FFmpeg"));

    // Default generated manifest with 0 embedded helpers succeeds cleanly
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    EmbeddedRuntimeExtractor extractor(tempDir.filePath("runtime"));
    const RuntimeExtractionReport report = extractor.ensureExtracted();
    QVERIFY(report.ok);
}

void Phase5Tests::testManifestParsingValidation()
{
    QList<EmbeddedHelperEntry> entries;
    QString err;

    // Invalid JSON
    QVERIFY(!EmbeddedRuntimeExtractor::parseManifestJson("{broken", &entries, &err));

    // Invalid SHA-256 length
    const QByteArray badHashJson = R"JSON({
        "appVersion": "1.0.0",
        "helpers": [
            {"fileName": "yt-dlp.exe", "resourcePath": ":/runtime/yt-dlp.exe", "sha256": "1234"}
        ]
    })JSON";
    QVERIFY(!EmbeddedRuntimeExtractor::parseManifestJson(badHashJson, &entries, &err));

    // Valid manifest
    const QString validSha = sha256Hex("SAMPLE_BINARY");
    const QByteArray goodJson = QString(R"JSON({
        "appVersion": "1.0.0",
        "helpers": [
            {"fileName": "yt-dlp.exe", "resourcePath": ":/runtime/yt-dlp.exe", "sha256": "%1", "size": 13}
        ]
    })JSON").arg(validSha).toUtf8();

    QVERIFY(EmbeddedRuntimeExtractor::parseManifestJson(goodJson, &entries, &err));
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries.first().fileName, QStringLiteral("yt-dlp.exe"));
    QCOMPARE(entries.first().expectedSha256Hex, validSha);
    QCOMPARE(entries.first().expectedSize, qint64(13));
}

void Phase5Tests::testFirstRunAtomicExtractionAndReuse()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QByteArray payload = "MZ_FAKE_STANDALONE_YTDLP_BINARY_V1";
    const QString sourceResFile = writeFileBytes(tempDir.filePath("pkg_src/yt-dlp.exe"), payload);
    const QString runtimeDir = tempDir.filePath("extracted_runtime/1.0.0");

    EmbeddedHelperEntry entry;
    entry.fileName = "yt-dlp.exe";
    entry.resourcePath = sourceResFile; // QFile supports both :/ resource and local paths
    entry.expectedSha256Hex = sha256Hex(payload);
    entry.expectedSize = payload.size();

    EmbeddedRuntimeExtractor extractor(runtimeDir);

    // 1. First run extracts atomically and verifies hash
    const RuntimeExtractionReport firstRun = extractor.extractEntries({entry});
    QVERIFY(firstRun.ok);
    QCOMPARE(firstRun.items.size(), 1);
    QVERIFY(!firstRun.items.first().reusedExisting);
    QVERIFY(!firstRun.items.first().repairedCorruptFile);
    QCOMPARE(readFileBytes(firstRun.items.first().extractedFilePath), payload);

    // 2. Second run detects matching SHA-256 and reuses existing file without overwriting
    const RuntimeExtractionReport secondRun = extractor.extractEntries({entry});
    QVERIFY(secondRun.ok);
    QVERIFY(secondRun.items.first().reusedExisting);
}

void Phase5Tests::testCorruptExtractedHelperDetectedAndRepaired()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QByteArray cleanPayload = "MZ_VALID_FFMPEG_STATIC_BINARY_BYTES";
    const QString sourceResFile = writeFileBytes(tempDir.filePath("src/ffmpeg.exe"), cleanPayload);
    const QString runtimeDir = tempDir.filePath("runtime/1.0.0");
    const QString targetExe = QDir(runtimeDir).filePath("ffmpeg.exe");

    // Pre-populate corrupt / truncated helper on disk
    writeFileBytes(targetExe, "CORRUPTED_PARTIAL_BYTES");

    EmbeddedHelperEntry entry;
    entry.fileName = "ffmpeg.exe";
    entry.resourcePath = sourceResFile;
    entry.expectedSha256Hex = sha256Hex(cleanPayload);
    entry.expectedSize = cleanPayload.size();

    EmbeddedRuntimeExtractor extractor(runtimeDir);
    const RuntimeExtractionReport report = extractor.extractEntries({entry});
    QVERIFY(report.ok);
    QVERIFY(report.items.first().repairedCorruptFile);
    QCOMPARE(readFileBytes(targetExe), cleanPayload);
}

void Phase5Tests::testTamperedPayloadHashMismatchPreservesExistingHelper()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QByteArray workingOldBinary = "MZ_WORKING_PREVIOUS_HELPER_V1";
    const QByteArray tamperedNewSource = "MZ_CORRUPTED_OR_TAMPERED_PAYLOAD";

    const QString runtimeDir = tempDir.filePath("runtime_rollback");
    const QString existingExe = writeFileBytes(QDir(runtimeDir).filePath("yt-dlp.exe"), workingOldBinary);
    const QString badSource = writeFileBytes(tempDir.filePath("src/bad_ytdlp.exe"), tamperedNewSource);

    EmbeddedHelperEntry entry;
    entry.fileName = "yt-dlp.exe";
    entry.resourcePath = badSource;
    // Manifest expects a different legitimate SHA-256
    entry.expectedSha256Hex = sha256Hex("MZ_LEGITIMATE_EXPECTED_V2");
    entry.expectedSize = tamperedNewSource.size();

    EmbeddedRuntimeExtractor extractor(runtimeDir);
    const RuntimeExtractionReport report = extractor.extractEntries({entry});

    QVERIFY(!report.ok);
    QVERIFY(report.items.first().rolledBackPrevious);
    // Previous working binary MUST remain completely untouched on disk!
    QCOMPARE(readFileBytes(existingExe), workingOldBinary);
}

void Phase5Tests::testCustomHelperSettingsPersistence()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString customYt = writeFileBytes(tempDir.filePath("custom/my-yt-dlp.exe"), "MZ_YT");
    const QString customFf = writeFileBytes(tempDir.filePath("custom/my-ffmpeg.exe"), "MZ_FF");
    const QString settingsFile = tempDir.filePath("settings.json");

    SettingsService svc(settingsFile);
    AppSettings s = AppSettings::defaults();
    s.customYtDlpPath = customYt;
    s.customFfmpegPath = customFf;
    QVERIFY(svc.save(s));

    const SettingsLoadResult loaded = svc.load();
    QCOMPARE(loaded.settings.customYtDlpPath, customYt);
    QCOMPARE(loaded.settings.customFfmpegPath, customFf);

    RuntimeLocator locator;
    locator.setYtDlpOverride(loaded.settings.customYtDlpPath);
    locator.setFfmpegOverride(loaded.settings.customFfmpegPath);
    QVERIFY(locator.locateYtDlp().found);
    QVERIFY(locator.locateFfmpeg().found);
}

QTEST_GUILESS_MAIN(Phase5Tests)
#include "tst_phase5.moc"
