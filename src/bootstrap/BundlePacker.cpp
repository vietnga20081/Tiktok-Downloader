#include "bootstrap/SingleExeFormat.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QQueue>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <cstdio>
#include <cstring>

namespace {

bool copyFileOverwrite(const QString &src, const QString &dst)
{
    QFileInfo dstInfo(dst);
    QDir().mkpath(dstInfo.absolutePath());
    if (QFile::exists(dst)) {
        QFile::remove(dst);
    }
    return QFile::copy(src, dst);
}

QStringList listDirectDllImports(const QString &objdumpExe, const QString &peFilePath)
{
    QProcess proc;
    proc.start(objdumpExe, {QStringLiteral("-p"), peFilePath});
    if (!proc.waitForFinished(15000)) {
        return {};
    }
    const QString out = QString::fromUtf8(proc.readAllStandardOutput());
    QStringList dlls;
    static const QRegularExpression dllRe(
        QStringLiteral(R"re(DLL Name:\s*([^\r\n]+))re"),
        QRegularExpression::CaseInsensitiveOption);
    auto it = dllRe.globalMatch(out);
    while (it.hasNext()) {
        const QString name = it.next().captured(1).trimmed();
        if (!name.isEmpty()) {
            dlls.append(name);
        }
    }
    return dlls;
}

bool resolveDllClosureIntoDir(const QString &objdumpExe,
                              const QStringList &seedBinaries,
                              const QString &targetDllDir,
                              const QStringList &searchDirs)
{
    QQueue<QString> queue;
    QSet<QString> inspectedFiles;

    for (const QString &seed : seedBinaries) {
        const QString abs = QFileInfo(seed).absoluteFilePath();
        if (QFileInfo::exists(abs) && !inspectedFiles.contains(abs.toLower())) {
            inspectedFiles.insert(abs.toLower());
            queue.enqueue(abs);
        }
    }

    while (!queue.isEmpty()) {
        const QString currentBinary = queue.dequeue();
        const QStringList imports = listDirectDllImports(objdumpExe, currentBinary);

        for (const QString &dllName : imports) {
            QString foundSourceDll;
            for (const QString &dirPath : searchDirs) {
                if (dirPath.trimmed().isEmpty()) {
                    continue;
                }
                const QString candidate = QDir(dirPath).filePath(dllName);
                if (QFileInfo::exists(candidate)) {
                    foundSourceDll = candidate;
                    break;
                }
            }
            if (foundSourceDll.isEmpty()) {
                // Standard Windows OS system DLL (KERNEL32.dll, USER32.dll, BCRYPT.dll, etc.)
                continue;
            }

            const QString targetInStage = QDir(targetDllDir).filePath(dllName);
            if (!QFileInfo::exists(targetInStage)) {
                if (!copyFileOverwrite(foundSourceDll, targetInStage)) {
                    std::fprintf(stderr, "[BundlePacker] Failed copying DLL: %s\n",
                                 dllName.toUtf8().constData());
                    return false;
                }
            }

            const QString absTarget = QFileInfo(targetInStage).absoluteFilePath();
            if (!inspectedFiles.contains(absTarget.toLower())) {
                inspectedFiles.insert(absTarget.toLower());
                queue.enqueue(absTarget);
            }
        }
    }

    return true;
}

bool stageQtAndRuntimeDependencies(const QString &stageDir,
                                   const QString &compilerBinDir,
                                   const QString &optionalYtDlpSource,
                                   const QString &optionalFfmpegSource)
{
    QString objdumpExe = QDir(compilerBinDir).filePath(QStringLiteral("objdump.exe"));
    if (!QFileInfo::exists(objdumpExe)) {
        objdumpExe = QStandardPaths::findExecutable(QStringLiteral("objdump"));
    }
    if (objdumpExe.isEmpty() || !QFileInfo::exists(objdumpExe)) {
        std::fprintf(stderr, "[BundlePacker] Missing objdump.exe for transitive DLL verification.\n");
        return false;
    }

    const QString appExeInStage = QDir(stageDir).filePath(QStringLiteral("TikTokDownloader.exe"));

    // 1. Run windeployqt6 on TikTokDownloader.exe ONLY (before adding runtime/ helpers)
    QString windeployExe = QDir(compilerBinDir).filePath(QStringLiteral("windeployqt6.exe"));
    if (!QFileInfo::exists(windeployExe)) {
        windeployExe = QStandardPaths::findExecutable(QStringLiteral("windeployqt6"));
    }
    if (!QFileInfo::exists(windeployExe)) {
        windeployExe = QStandardPaths::findExecutable(QStringLiteral("windeployqt"));
    }
    if (windeployExe.isEmpty() || !QFileInfo::exists(windeployExe)) {
        std::fprintf(stderr, "[BundlePacker] Missing windeployqt6/windeployqt.\n");
        return false;
    }

    QProcess deployProc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PATH"),
               QDir::toNativeSeparators(compilerBinDir) + QLatin1Char(';')
                   + env.value(QStringLiteral("PATH")));
    deployProc.setProcessEnvironment(env);
    deployProc.start(windeployExe, {
        QStringLiteral("--no-translations"),
        QStringLiteral("--no-opengl-sw"),
        QStringLiteral("--no-system-d3d-compiler"),
        QStringLiteral("--no-quick-import"),
        QDir::toNativeSeparators(appExeInStage)
    });
    if (!deployProc.waitForFinished(60000) || deployProc.exitCode() != 0) {
        std::fprintf(stderr, "[BundlePacker] windeployqt failed: %s\n",
                     deployProc.readAllStandardError().constData());
        return false;
    }

    // 2. Resolve transitive DLLs for TikTokDownloader.exe and all staged Qt plugin DLLs
    QStringList appSeeds;
    QDirIterator stageScanner(stageDir,
                              QStringList{QStringLiteral("*.exe"), QStringLiteral("*.dll")},
                              QDir::Files,
                              QDirIterator::Subdirectories);
    while (stageScanner.hasNext()) {
        appSeeds.append(stageScanner.next());
    }
    if (!resolveDllClosureIntoDir(objdumpExe, appSeeds, stageDir, {compilerBinDir})) {
        return false;
    }

    // 3. Stage standalone yt-dlp.exe and ffmpeg.exe (+ transitive FFmpeg DLLs) into runtime/
    const QString runtimeStageDir = QDir(stageDir).filePath(QStringLiteral("runtime"));
    if (!optionalYtDlpSource.isEmpty() && QFileInfo::exists(optionalYtDlpSource)) {
        const QString ytStageExe = QDir(runtimeStageDir).filePath(QStringLiteral("yt-dlp.exe"));
        if (!copyFileOverwrite(optionalYtDlpSource, ytStageExe)) {
            return false;
        }
        const QString ytSourceDir = QFileInfo(optionalYtDlpSource).absolutePath();
        if (!resolveDllClosureIntoDir(
                objdumpExe, {ytStageExe}, runtimeStageDir, {ytSourceDir, compilerBinDir})) {
            return false;
        }
    }

    if (!optionalFfmpegSource.isEmpty() && QFileInfo::exists(optionalFfmpegSource)) {
        const QString ffStageExe = QDir(runtimeStageDir).filePath(QStringLiteral("ffmpeg.exe"));
        if (!copyFileOverwrite(optionalFfmpegSource, ffStageExe)) {
            return false;
        }
        const QString ffSourceDir = QFileInfo(optionalFfmpegSource).absolutePath();
        if (!resolveDllClosureIntoDir(
                objdumpExe, {ffStageExe}, runtimeStageDir, {ffSourceDir, compilerBinDir})) {
            return false;
        }
    }

    return QFileInfo::exists(QDir(stageDir).filePath(QStringLiteral("platforms/qwindows.dll")));
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();

    auto getArg = [&](const QString &flag) -> QString {
        const qsizetype idx = args.indexOf(flag);
        return (idx >= 0 && idx + 1 < args.size()) ? args.at(idx + 1) : QString();
    };

    const QString stubPath = getArg(QStringLiteral("--stub"));
    const QString appExePath = getArg(QStringLiteral("--app"));
    const QString noticesPath = getArg(QStringLiteral("--notices"));
    const QString compilerBinDir = getArg(QStringLiteral("--compiler-bin"));
    const QString stageDir = getArg(QStringLiteral("--stage"));
    const QString outputExePath = getArg(QStringLiteral("--out"));
    const QString optionalYtDlp = getArg(QStringLiteral("--ytdlp"));
    const QString optionalFfmpeg = getArg(QStringLiteral("--ffmpeg"));

    if (stubPath.isEmpty() || appExePath.isEmpty() || noticesPath.isEmpty()
        || compilerBinDir.isEmpty() || stageDir.isEmpty() || outputExePath.isEmpty()) {
        std::fprintf(stderr, "Usage: TikTokBundlePacker --stub <stub.exe> --app <app.exe> "
                             "--notices <THIRD_PARTY_NOTICES.txt> --compiler-bin <binDir> "
                             "--stage <stageDir> --out <portable.exe> "
                             "[--ytdlp <yt-dlp.exe>] [--ffmpeg <ffmpeg.exe>]\n");
        return 1;
    }

    QDir stage(stageDir);
    if (stage.exists()) {
        stage.removeRecursively();
    }
    stage.mkpath(QStringLiteral("."));

    if (!copyFileOverwrite(appExePath, stage.filePath(QStringLiteral("TikTokDownloader.exe")))
        || !copyFileOverwrite(noticesPath, stage.filePath(QStringLiteral("THIRD_PARTY_NOTICES.txt")))) {
        std::fprintf(stderr, "[BundlePacker] Failed copying base application files.\n");
        return 2;
    }

    if (!stageQtAndRuntimeDependencies(stageDir, compilerBinDir, optionalYtDlp, optionalFfmpeg)) {
        return 3;
    }

    // Collect files: guarantee TikTokDownloader.exe is entry #0 for fast startup verification
    QStringList relFiles;
    relFiles.append(QStringLiteral("TikTokDownloader.exe"));

    QDirIterator collectIt(stageDir, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    QStringList otherFiles;
    while (collectIt.hasNext()) {
        collectIt.next();
        const QString rel = stage.relativeFilePath(collectIt.filePath()).replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (rel.compare(QLatin1String("TikTokDownloader.exe"), Qt::CaseInsensitive) != 0) {
            otherFiles.append(rel);
        }
    }
    otherFiles.sort(Qt::CaseInsensitive);
    relFiles.append(otherFiles);

    QFile stubFile(stubPath);
    if (!stubFile.open(QIODevice::ReadOnly)) {
        std::fprintf(stderr, "[BundlePacker] Cannot open stub executable.\n");
        return 4;
    }
    const QByteArray stubBytes = stubFile.readAll();
    stubFile.close();

    QDir().mkpath(QFileInfo(outputExePath).absolutePath());
    QSaveFile outExe(outputExePath);
    if (!outExe.open(QIODevice::WriteOnly)) {
        std::fprintf(stderr, "[BundlePacker] Cannot open output file: %s\n",
                     outputExePath.toUtf8().constData());
        return 5;
    }

    if (outExe.write(stubBytes) != stubBytes.size()) {
        return 6;
    }

    const uint64_t payloadOffset = static_cast<uint64_t>(stubBytes.size());
    uint64_t payloadSize = 0;
    QCryptographicHash payloadHasher(QCryptographicHash::Sha256);

    auto writeToPayload = [&](const void *data, qsizetype len) -> bool {
        if (len <= 0) {
            return true;
        }
        if (outExe.write(static_cast<const char *>(data), len) != len) {
            return false;
        }
        payloadHasher.addData(QByteArrayView(static_cast<const char *>(data), len));
        payloadSize += static_cast<uint64_t>(len);
        return true;
    };

    const uint32_t entryCount = static_cast<uint32_t>(relFiles.size());
    if (!writeToPayload(&entryCount, sizeof(entryCount))) {
        return 7;
    }

    for (const QString &rel : relFiles) {
        QFile f(stage.filePath(rel));
        if (!f.open(QIODevice::ReadOnly)) {
            std::fprintf(stderr, "[BundlePacker] Failed reading staged file: %s\n",
                         rel.toUtf8().constData());
            return 8;
        }
        const QByteArray raw = f.readAll();
        f.close();

        const QByteArray fileSha = QCryptographicHash::hash(raw, QCryptographicHash::Sha256);
        QByteArray zlibStream;
        if (!raw.isEmpty()) {
            const QByteArray qtCompressed = qCompress(raw, 6);
            zlibStream = qtCompressed.mid(4);
        }

        const QByteArray relUtf8 = rel.toUtf8();
        ttd_bundle::BundleEntryHeader hdr{};
        hdr.relPathBytes = static_cast<uint32_t>(relUtf8.size());
        hdr.uncompressedSize = static_cast<uint64_t>(raw.size());
        hdr.compressedSize = static_cast<uint64_t>(zlibStream.size());
        std::memcpy(hdr.fileSha256, fileSha.constData(), 32);

        if (!writeToPayload(&hdr, sizeof(hdr))
            || !writeToPayload(relUtf8.constData(), relUtf8.size())
            || !writeToPayload(zlibStream.constData(), zlibStream.size())) {
            return 9;
        }
    }

    const QByteArray finalPayloadSha = payloadHasher.result();
    ttd_bundle::BundleTrailer trailer{};
    std::memcpy(trailer.magic, ttd_bundle::kTrailerMagic, 8);
    trailer.payloadOffset = payloadOffset;
    trailer.payloadSize = payloadSize;
    std::memcpy(trailer.payloadSha256, finalPayloadSha.constData(), 32);

    if (outExe.write(reinterpret_cast<const char *>(&trailer), sizeof(trailer)) != sizeof(trailer)
        || !outExe.commit()) {
        std::fprintf(stderr, "[BundlePacker] Failed committing output Single EXE.\n");
        return 10;
    }

    std::printf("[BundlePacker] Packed %u files into Full Single EXE: %s (%.2f MiB)\n",
                entryCount,
                outputExePath.toUtf8().constData(),
                QFileInfo(outputExePath).size() / (1024.0 * 1024.0));
    return 0;
}
