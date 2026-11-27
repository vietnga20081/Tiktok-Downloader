#include "core/DownloadOptions.h"
#include "core/DownloadState.h"
#include "core/DownloadTask.h"
#include "infrastructure/ArchiveRepository.h"
#include "infrastructure/FileSystem.h"
#include "infrastructure/ProgressParser.h"
#include "infrastructure/YtDlpProcess.h"
#include "services/DownloadQueueService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

class DownloadTests final : public QObject
{
    Q_OBJECT

private slots:
    void testStateMachineTransitions();
    void testProgressParserVariants();
    void testArchiveRepositoryHitMissAndIdempotence();
    void testFileSystemUnicodeSpacesAndSecurity();
    void testCommandBuilderArguments();
    void testQueueSingleAndMultipleSequentialDownloads();
    void testQueueArchivePreCheckSkip();
    void testQueueExitZeroWithoutFileFails();
    void testQueuePauseWaitsForProcessAndResumeContinues();
    void testQueueStopPreservesPartAndHaltsPending();
    void testQueueErrorsAndAggregateNeverExceeds100();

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

    static QString writeDummyFile(const QString &path, const QByteArray &content = "MP4_PAYLOAD")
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

    static DownloadTask makeSampleTask(int rowIndex, const QString &id, const QString &title)
    {
        DownloadTask t;
        t.rowIndex = rowIndex;
        t.video.id = id;
        t.video.title = title;
        t.video.uploader = QStringLiteral("viet_creator");
        t.video.uploadDate = QStringLiteral("20261120");
        t.video.webpageUrl = QString("https://www.tiktok.com/@viet_creator/video/%1").arg(id);
        return t;
    }
};

void DownloadTests::testStateMachineTransitions()
{
    // Valid transitions
    DownloadState st = DownloadState::Queued;
    QVERIFY(!DownloadStateMachine::transition(st, DownloadState::Completed)); // Cannot jump directly
    QVERIFY(DownloadStateMachine::transition(st, DownloadState::Preparing));
    QVERIFY(DownloadStateMachine::transition(st, DownloadState::Downloading));
    QVERIFY(DownloadStateMachine::transition(st, DownloadState::Paused));
    QVERIFY(DownloadStateMachine::transition(st, DownloadState::Preparing));
    QVERIFY(DownloadStateMachine::transition(st, DownloadState::Downloading));
    QVERIFY(DownloadStateMachine::transition(st, DownloadState::ProcessingAudio));
    QVERIFY(DownloadStateMachine::transition(st, DownloadState::Completed));
    QVERIFY(DownloadStateMachine::isTerminal(st));

    // Completed is immutable
    QVERIFY(!DownloadStateMachine::transition(st, DownloadState::Failed));
    QVERIFY(!DownloadStateMachine::transition(st, DownloadState::Queued));

    // Stopping path & re-queue from Stopped
    DownloadState stopFlow = DownloadState::Downloading;
    QVERIFY(DownloadStateMachine::transition(stopFlow, DownloadState::Stopping));
    QVERIFY(DownloadStateMachine::transition(stopFlow, DownloadState::Stopped));
    QVERIFY(DownloadStateMachine::transition(stopFlow, DownloadState::Queued));
}

void DownloadTests::testProgressParserVariants()
{
    // Standard progress line
    const auto ev1 = ProgressParser::parseLine(
        "[download]  45.5% of   10.00MiB at    2.50MiB/s ETA 00:04");
    QCOMPARE(ev1.type, ParsedOutputEvent::Type::Progress);
    QVERIFY(qAbs(ev1.progress.percent - 45.5) < 0.001);
    QCOMPARE(ev1.progress.totalBytes, qint64(10 * 1024 * 1024));
    QVERIFY(ev1.progress.speedBytesPerSecond > 2.4 * 1024 * 1024);
    QCOMPARE(ev1.progress.etaSeconds, 4);

    // Approximate size (~), HH:MM:SS ETA
    const auto ev2 = ProgressParser::parseLine(
        "[download]   9.2% of ~ 50.00MiB at  800.00KiB/s ETA 01:02:03");
    QCOMPARE(ev2.type, ParsedOutputEvent::Type::Progress);
    QVERIFY(qAbs(ev2.progress.percent - 9.2) < 0.001);
    QCOMPARE(ev2.progress.etaSeconds, 3723);

    // Unknown size and Unknown ETA
    const auto ev3 = ProgressParser::parseLine(
        "[download]  33.0% of Unknown B at Unknown B/s ETA Unknown");
    QCOMPARE(ev3.type, ParsedOutputEvent::Type::Progress);
    QVERIFY(qAbs(ev3.progress.percent - 33.0) < 0.001);
    QCOMPARE(ev3.progress.totalBytes, qint64(0));
    QCOMPARE(ev3.progress.etaSeconds, -1);

    // Percent clamping (>100 should clamp to 100)
    const auto evClamp = ProgressParser::parseLine("[download] 104.2% of 5.00MiB at 1.00MiB/s");
    QCOMPARE(evClamp.type, ParsedOutputEvent::Type::Progress);
    QCOMPARE(evClamp.progress.percent, 100.0);

    // Destination, Merger, AlreadyDownloaded, ArchiveSkipped
    const auto destEv = ProgressParser::parseLine(
        "[download] Destination: G:\\Videos\\TikTok\\@viet\\20261120_Tiêu đề có dấu_73001.mp4");
    QCOMPARE(destEv.type, ParsedOutputEvent::Type::Destination);
    QVERIFY(destEv.filePath.endsWith("20261120_Tiêu đề có dấu_73001.mp4"));

    const auto mergerEv = ProgressParser::parseLine(
        "[Merger] Merging formats into \"G:\\Videos\\TikTok\\merged_73002.mp4\"");
    QCOMPARE(mergerEv.type, ParsedOutputEvent::Type::Destination);
    QCOMPARE(mergerEv.filePath, QStringLiteral("G:\\Videos\\TikTok\\merged_73002.mp4"));

    const auto alreadyEv = ProgressParser::parseLine(
        "[download] G:\\Videos\\TikTok\\clip_73003.mp4 has already been downloaded");
    QCOMPARE(alreadyEv.type, ParsedOutputEvent::Type::AlreadyDownloaded);
    QCOMPARE(alreadyEv.filePath, QStringLiteral("G:\\Videos\\TikTok\\clip_73003.mp4"));

    const auto archEv = ProgressParser::parseLine(
        "[download] 7300000000000000099: has already been recorded in the archive");
    QCOMPARE(archEv.type, ParsedOutputEvent::Type::ArchiveSkipped);
}

void DownloadTests::testArchiveRepositoryHitMissAndIdempotence()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString root = tempDir.filePath("Thư mục Lưu Video");

    QVERIFY(!ArchiveRepository::contains(root, "7311111111111111111"));
    QVERIFY(ArchiveRepository::record(root, "7311111111111111111"));
    QVERIFY(ArchiveRepository::contains(root, "7311111111111111111"));

    // Recording same ID again should be idempotent (single entry)
    QVERIFY(ArchiveRepository::record(root, "7311111111111111111"));
    QFile f(ArchiveRepository::archiveFilePath(root));
    QVERIFY(f.fileName().endsWith("downloaded.txt"));
    QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content = QString::fromUtf8(f.readAll());
    QCOMPARE(content.count("7311111111111111111"), 1);

    // Also detects downloaded.txt inside @MS4w... channel subfolder AND existing *_id.mp4 files
    const QString secSubdir = QDir(root).filePath("@MS4wLjABAAAA_SUBFOLDER");
    writeDummyFile(QDir(secSubdir).filePath("downloaded.txt"), "tiktok 7712509702994709767\n");
    writeDummyFile(QDir(root).filePath("20261117_Clip_7709150722192837896_noisy.mp4"), "MP4");

    const QSet<QString> allIds = ArchiveRepository::loadArchivedIds(root);
    QVERIFY(allIds.contains("7712509702994709767"));
    QVERIFY(allIds.contains("7709150722192837896"));
}

void DownloadTests::testFileSystemUnicodeSpacesAndSecurity()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    // Vietnamese Unicode folder with spaces
    DownloadOptions opts;
    opts.outputRoot = tempDir.filePath("Thư mục tải TikTok 2026");
    opts.createChannelFolder = true;

    VideoItem item;
    item.id = "7322222222222222222";
    item.uploader = "kênh_việt<>:\"|?*";
    item.title = "Video kiểm thử tiếng Việt";
    item.webpageUrl = "https://www.tiktok.com/@kenh/video/7322222222222222222";

    const ResolvedOutputSpec spec = FileSystem::prepareTaskOutput(opts, item);
    QVERIFY(spec.ok);
    QVERIFY(QDir(spec.targetDirectory).exists());
    QVERIFY(FileSystem::isPathInsideRoot(opts.outputRoot, spec.targetDirectory));
    QVERIFY(spec.outputTemplate.contains("%(upload_date|NA)s_%(title).60s_%(id)s.%(ext)s"));

    // Reserved Windows device names & traversal rejection
    QCOMPARE(FileSystem::sanitizeWindowsSegment("CON"), QStringLiteral("_CON"));
    QVERIFY(FileSystem::sanitizeWindowsSegment("..").isEmpty());
    QVERIFY(!FileSystem::isPathInsideRoot(opts.outputRoot, tempDir.path()));

    // Verify .part is NOT accepted as final output, while non-empty .mp4 IS accepted
    const QString partFile = QDir(spec.targetDirectory).filePath("20261120_Clip_7322222222222222222.mp4.part");
    writeDummyFile(partFile, "PARTIAL_DATA");
    QVERIFY(FileSystem::hasPartFileForVideo(spec.targetDirectory, QString(), item.id));
    QVERIFY(FileSystem::verifyFinalOutputFile(QString(), spec.targetDirectory, item.id).isEmpty());

    const QString finalFile = QDir(spec.targetDirectory).filePath("20261120_Clip_7322222222222222222.mp4");
    writeDummyFile(finalFile, "COMPLETE_MP4_DATA");
    QCOMPARE(FileSystem::verifyFinalOutputFile(QString(), spec.targetDirectory, item.id),
             QFileInfo(finalFile).absoluteFilePath());
}

void DownloadTests::testCommandBuilderArguments()
{
    DownloadTask task = makeSampleTask(0, "7333333333333333333", "Sample");
    task.outputTemplate = "G:\\Out\\@viet_creator\\%(upload_date|NA)s_%(title).60s_%(id)s.%(ext)s";

    DownloadOptions opts;
    opts.outputRoot = "G:\\Out";
    opts.archiveEnabled = true;
    opts.cookieBrowser = CookieBrowser::Firefox;
    opts.formatSelector = "mp4/best";

    const QStringList args = DownloadQueueService::buildDownloadArgs(task, opts);
    QVERIFY(args.contains("--newline"));
    QVERIFY(args.contains("--continue"));
    QVERIFY(args.contains("--no-playlist"));
    QVERIFY(args.contains("--windows-filenames"));
    QVERIFY(args.contains("mp4/best"));
    QVERIFY(args.contains("--download-archive"));
    QVERIFY(args.contains("firefox"));
    QCOMPARE(args.at(args.size() - 2), QStringLiteral("--"));
    QCOMPARE(args.last(), task.video.webpageUrl);
}

void DownloadTests::testQueueSingleAndMultipleSequentialDownloads()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString outRoot = tempDir.filePath("Downloads");

    auto *fakeRunner = new FakeYtDlpRunner();
    DownloadQueueService queue(fakeRunner);
    queue.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    fakeRunner->setHandler([&](const ProcessRunSpec &spec) {
        const QString url = spec.arguments.last();
        const QString id = url.section('/', -1);
        const QString outFile = QDir(outRoot).filePath(
            QString("@viet_creator/20261120_Video_%1.mp4").arg(id));
        writeDummyFile(outFile);

        ProcessRunResult res;
        res.started = true;
        res.exitCode = 0;
        res.simulatedStdOutLines = {
            QString("[download] Destination: %1").arg(QDir::toNativeSeparators(outFile)),
            QStringLiteral("[download]  50.0% of 8.00MiB at 4.00MiB/s ETA 00:01"),
            QStringLiteral("[download] 100% of 8.00MiB in 00:02 at 4.00MiB/s")
        };
        return res;
    });

    QSignalSpy finishedSpy(&queue, &DownloadQueueService::queueFinished);

    DownloadOptions opts;
    opts.outputRoot = outRoot;
    opts.createChannelFolder = true;
    opts.archiveEnabled = true;

    const QList<DownloadTask> tasks = {
        makeSampleTask(0, "7340000000000000001", "Video Một"),
        makeSampleTask(1, "7340000000000000002", "Video Hai")
    };

    QVERIFY(queue.startQueue(tasks, opts));
    QVERIFY(finishedSpy.wait(3000));

    QCOMPARE(fakeRunner->recordedSpecs().size(), 2);
    QCOMPARE(queue.status(), DownloadQueueService::QueueStatus::Completed);
    QCOMPARE(queue.aggregateProgress().completedTasks, 2);
    QCOMPARE(queue.aggregateProgress().overallPercent, 100.0);
    QVERIFY(ArchiveRepository::contains(outRoot, "7340000000000000001"));
    QVERIFY(ArchiveRepository::contains(outRoot, "7340000000000000002"));
}

void DownloadTests::testQueueArchivePreCheckSkip()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString outRoot = tempDir.filePath("ArchiveSkipOut");

    QVERIFY(ArchiveRepository::record(outRoot, "7350000000000000001"));

    auto *fakeRunner = new FakeYtDlpRunner();
    DownloadQueueService queue(fakeRunner);
    queue.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    QSignalSpy finishedSpy(&queue, &DownloadQueueService::queueFinished);

    DownloadOptions opts;
    opts.outputRoot = outRoot;
    opts.archiveEnabled = true;

    QVERIFY(queue.startQueue({makeSampleTask(0, "7350000000000000001", "Cached Video")}, opts));
    QVERIFY(finishedSpy.wait(2000));

    // Should NOT spawn yt-dlp at all when archive.txt already has the ID
    QCOMPARE(fakeRunner->recordedSpecs().size(), 0);
    QCOMPARE(queue.tasks().first().state, DownloadState::Completed);
    QVERIFY(queue.tasks().first().skippedByArchive);
    QCOMPARE(queue.aggregateProgress().overallPercent, 100.0);
}

void DownloadTests::testQueueExitZeroWithoutFileFails()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    auto *fakeRunner = new FakeYtDlpRunner();
    DownloadQueueService queue(fakeRunner);
    queue.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    // Fake runner claims 100% and exitCode 0, but writes NO file to disk!
    ProcessRunResult fakeOkNoFile;
    fakeOkNoFile.started = true;
    fakeOkNoFile.exitCode = 0;
    fakeOkNoFile.simulatedStdOutLines = {
        "[download] 100% of 5.00MiB in 00:01 at 5.00MiB/s"
    };
    fakeRunner->enqueueResult(fakeOkNoFile);

    QSignalSpy finishedSpy(&queue, &DownloadQueueService::queueFinished);

    DownloadOptions opts;
    opts.outputRoot = tempDir.filePath("MissingFileOut");
    QVERIFY(queue.startQueue({makeSampleTask(0, "7360000000000000001", "Ghost Video")}, opts));
    QVERIFY(finishedSpy.wait(2000));

    // Must NOT mark Completed solely from 100% progress without output file verification!
    QCOMPARE(queue.tasks().first().state, DownloadState::Failed);
    QCOMPARE(queue.aggregateProgress().completedTasks, 0);
    QCOMPARE(queue.aggregateProgress().failedTasks, 1);
    QVERIFY(queue.aggregateProgress().overallPercent < 100.0);
}

void DownloadTests::testQueuePauseWaitsForProcessAndResumeContinues()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString outRoot = tempDir.filePath("PauseResumeOut");
    const QString destPath = QDir(outRoot).filePath("@viet_creator/20261120_PauseClip_7370000000000000001.mp4");
    const QString partPath = destPath + ".part";

    auto *fakeRunner = new FakeYtDlpRunner();
    fakeRunner->setSimulatedDelayMs(600);

    DownloadQueueService queue(fakeRunner);
    queue.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    int invocationCount = 0;
    fakeRunner->setHandler([&](const ProcessRunSpec &spec) {
        ++invocationCount;
        ProcessRunResult res;
        res.started = true;
        res.exitCode = 0;

        if (invocationCount == 1) {
            writeDummyFile(partPath, "HALF_DOWNLOADED_BYTES");
            res.simulatedStdOutLines = {
                QString("[download] Destination: %1").arg(QDir::toNativeSeparators(destPath)),
                QStringLiteral("[download]  42.5% of 10.00MiB at 2.00MiB/s ETA 00:03")
            };
        } else {
            // Second run (Resume): verify --continue is passed and .part still exists!
            if (QFileInfo::exists(partPath) && spec.arguments.contains("--continue")) {
                QFile::remove(partPath);
                writeDummyFile(destPath, "FULL_COMPLETED_VIDEO");
            }
            res.simulatedStdOutLines = {
                QString("[download] Destination: %1").arg(QDir::toNativeSeparators(destPath)),
                QStringLiteral("[download] 100% of 10.00MiB in 00:02 at 5.00MiB/s")
            };
        }
        return res;
    });

    DownloadOptions opts;
    opts.outputRoot = outRoot;
    opts.createChannelFolder = true;

    QVERIFY(queue.startQueue({makeSampleTask(0, "7370000000000000001", "PauseClip")}, opts));

    // Let task start and emit 42.5% progress while process is still running
    QTest::qWait(80);
    QCOMPARE(queue.status(), DownloadQueueService::QueueStatus::Running);
    QVERIFY(qAbs(queue.tasks().first().progress.percent - 42.5) < 0.1);

    // Request Pause: moves to Pausing first, then Paused once runner confirms exit
    queue.pause();
    QTRY_COMPARE_WITH_TIMEOUT(queue.status(), DownloadQueueService::QueueStatus::Paused, 2000);
    QCOMPARE(queue.tasks().first().state, DownloadState::Paused);
    QVERIFY(QFileInfo::exists(partPath));

    // Resume faster
    fakeRunner->setSimulatedDelayMs(20);
    QSignalSpy finishedSpy(&queue, &DownloadQueueService::queueFinished);
    queue.resume();

    QVERIFY(finishedSpy.wait(2000));
    QCOMPARE(invocationCount, 2);
    QCOMPARE(queue.tasks().first().state, DownloadState::Completed);
    QVERIFY(QFileInfo::exists(destPath));
    QCOMPARE(queue.aggregateProgress().overallPercent, 100.0);
}

void DownloadTests::testQueueStopPreservesPartAndHaltsPending()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString outRoot = tempDir.filePath("StopOut");
    const QString partPath = QDir(outRoot).filePath("@viet_creator/20261120_Clip1_7380000000000000001.mp4.part");

    auto *fakeRunner = new FakeYtDlpRunner();
    fakeRunner->setSimulatedDelayMs(800);
    fakeRunner->setHandler([&](const ProcessRunSpec &) {
        writeDummyFile(partPath, "PART_DATA");
        ProcessRunResult res;
        res.started = true;
        res.exitCode = 0;
        res.simulatedStdOutLines = {
            "[download]  25.0% of 12.00MiB at 1.50MiB/s ETA 00:06"
        };
        return res;
    });

    DownloadQueueService queue(fakeRunner);
    queue.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    DownloadOptions opts;
    opts.outputRoot = outRoot;

    const QList<DownloadTask> tasks = {
        makeSampleTask(0, "7380000000000000001", "Clip 1"),
        makeSampleTask(1, "7380000000000000002", "Clip 2")
    };

    QSignalSpy finishedSpy(&queue, &DownloadQueueService::queueFinished);
    QVERIFY(queue.startQueue(tasks, opts));

    QTest::qWait(80);
    queue.stop();

    QVERIFY(finishedSpy.wait(2000));
    QCOMPARE(queue.status(), DownloadQueueService::QueueStatus::Stopped);
    QCOMPARE(fakeRunner->recordedSpecs().size(), 1); // Task 2 never launched
    QCOMPARE(queue.tasks().at(0).state, DownloadState::Stopped);
    QCOMPARE(queue.tasks().at(1).state, DownloadState::Stopped);
    QVERIFY(QFileInfo::exists(partPath)); // .part preserved
}

void DownloadTests::testQueueErrorsAndAggregateNeverExceeds100()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString outRoot = tempDir.filePath("ErrorOut");

    auto *fakeRunner = new FakeYtDlpRunner();
    DownloadQueueService queue(fakeRunner);
    queue.runtimeLocator().setYtDlpOverride(createDummyExecutable(tempDir));

    // Task 1: Disk full error at 95%
    ProcessRunResult errDisk;
    errDisk.started = true;
    errDisk.exitCode = 1;
    errDisk.simulatedStdOutLines = {"[download] 95.0% of 10.00MiB at 2.00MiB/s ETA 00:01"};
    errDisk.simulatedStdErrLines = {"ERROR: [Errno 28] No space left on device"};
    fakeRunner->enqueueResult(errDisk);

    // Task 2: Process crash after 150% bogus line -> clamped cleanly
    const QString okFile = QDir(outRoot).filePath("@viet_creator/20261120_Ok_7390000000000000002.mp4");
    fakeRunner->setHandler([&](const ProcessRunSpec &) {
        writeDummyFile(okFile);
        ProcessRunResult okRes;
        okRes.started = true;
        okRes.exitCode = 0;
        okRes.simulatedStdOutLines = {
            QString("[download] Destination: %1").arg(QDir::toNativeSeparators(okFile)),
            "[download] 180.0% of 5.00MiB at 5.00MiB/s ETA 00:00"
        };
        return okRes;
    });

    double maxObservedAggregate = 0.0;
    connect(&queue, &DownloadQueueService::aggregateProgressChanged,
            this, [&](const QueueAggregateProgress &agg) {
                maxObservedAggregate = qMax(maxObservedAggregate, agg.overallPercent);
                QVERIFY(agg.overallPercent >= 0.0 && agg.overallPercent <= 100.0);
            });

    QSignalSpy finishedSpy(&queue, &DownloadQueueService::queueFinished);

    DownloadOptions opts;
    opts.outputRoot = outRoot;

    const QList<DownloadTask> tasks = {
        makeSampleTask(0, "7390000000000000001", "DiskFullClip"),
        makeSampleTask(1, "7390000000000000002", "SuccessClip")
    };

    QVERIFY(queue.startQueue(tasks, opts));
    QVERIFY(finishedSpy.wait(3000));

    QVERIFY(maxObservedAggregate <= 100.0);
    QCOMPARE(queue.tasks().at(0).state, DownloadState::Failed);
    QVERIFY(queue.tasks().at(0).errorMessage.contains("đầy"));
    QCOMPARE(queue.tasks().at(1).state, DownloadState::Completed);
}

QTEST_GUILESS_MAIN(DownloadTests)
#include "tst_download.moc"
