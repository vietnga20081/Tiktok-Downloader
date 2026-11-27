#include "infrastructure/ArchiveRepository.h"
#include "infrastructure/FileSystem.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <QTextStream>

namespace {

void collectIdsFromArchiveFile(const QString &filePath, QSet<QString> &outIds)
{
    QFile file(filePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }

    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const qsizetype spaceIdx = line.indexOf(QLatin1Char(' '));
        if (spaceIdx > 0) {
            const QString recordedId = line.mid(spaceIdx + 1).trimmed();
            if (!recordedId.isEmpty()) {
                outIds.insert(recordedId);
            }
        } else {
            outIds.insert(line);
        }
    }
}

void collectIdsFromExistingMediaFiles(const QString &dirPath, QSet<QString> &outIds)
{
    if (dirPath.trimmed().isEmpty() || !QDir(dirPath).exists()) {
        return;
    }

    static const QRegularExpression mediaIdRe(
        QStringLiteral(R"re((?:^|[_\[])(\d{15,25})(?:_noisy)?(?:\]|\.[A-Za-z0-9]{2,5}$))re"),
        QRegularExpression::CaseInsensitiveOption);

    QDir dir(dirPath);
    const QFileInfoList files = dir.entryInfoList(
        QStringList{QStringLiteral("*.mp4"), QStringLiteral("*.mkv"), QStringLiteral("*.webm")},
        QDir::Files | QDir::NoDotAndDotDot);

    for (const QFileInfo &fi : files) {
        if (fi.size() <= 0) {
            continue;
        }
        const QRegularExpressionMatch m = mediaIdRe.match(fi.fileName());
        if (m.hasMatch()) {
            outIds.insert(m.captured(1));
        }
    }
}

} // namespace

QString ArchiveRepository::archiveFilePath(const QString &outputRoot)
{
    if (outputRoot.trimmed().isEmpty()) {
        return QString();
    }
    const QDir dir(QFileInfo(outputRoot.trimmed()).absoluteFilePath());
    const QString downloadedTxt = dir.filePath(QStringLiteral("downloaded.txt"));
    if (QFileInfo::exists(downloadedTxt)) {
        return downloadedTxt;
    }
    const QString archiveTxt = dir.filePath(QStringLiteral("archive.txt"));
    if (QFileInfo::exists(archiveTxt)) {
        return archiveTxt;
    }
    // Default to downloaded.txt for 100% compatibility with original download.py
    return downloadedTxt;
}

QString ArchiveRepository::resolveWritableArchivePath(const QString &outputRoot,
                                                      const QString &targetDirectory)
{
    const QString cleanTarget = targetDirectory.trimmed();
    const QString cleanRoot = outputRoot.trimmed();

    if (!cleanTarget.isEmpty()) {
        const QDir tDir(QFileInfo(cleanTarget).absoluteFilePath());
        if (QFileInfo::exists(tDir.filePath(QStringLiteral("downloaded.txt")))) {
            return tDir.filePath(QStringLiteral("downloaded.txt"));
        }
        if (QFileInfo::exists(tDir.filePath(QStringLiteral("archive.txt")))) {
            return tDir.filePath(QStringLiteral("archive.txt"));
        }
    }

    if (!cleanRoot.isEmpty()) {
        const QDir rDir(QFileInfo(cleanRoot).absoluteFilePath());
        if (QFileInfo::exists(rDir.filePath(QStringLiteral("downloaded.txt")))) {
            return rDir.filePath(QStringLiteral("downloaded.txt"));
        }
        if (QFileInfo::exists(rDir.filePath(QStringLiteral("archive.txt")))) {
            return rDir.filePath(QStringLiteral("archive.txt"));
        }
    }

    return archiveFilePath(!cleanTarget.isEmpty() ? cleanTarget : cleanRoot);
}

QSet<QString> ArchiveRepository::loadArchivedIds(const QString &outputRoot,
                                                 const QString &uploader,
                                                 const QString &channelId)
{
    QSet<QString> ids;
    if (outputRoot.trimmed().isEmpty()) {
        return ids;
    }

    const QString absRoot = QFileInfo(outputRoot.trimmed()).absoluteFilePath();
    QDir rootDir(absRoot);
    if (!rootDir.exists()) {
        return ids;
    }

    QStringList dirsToInspect;
    dirsToInspect.append(absRoot);

    // Also inspect parent directory if user pointed outputRoot inside an @channel subfolder
    if (rootDir.dirName().startsWith(QLatin1Char('@'))) {
        QDir parentDir = rootDir;
        if (parentDir.cdUp()) {
            dirsToInspect.append(parentDir.absolutePath());
        }
    }

    if (!uploader.trimmed().isEmpty()) {
        QString handle = uploader.trimmed();
        if (handle.startsWith(QLatin1Char('@'))) {
            handle.remove(0, 1);
        }
        const QString safeHandle = FileSystem::sanitizeWindowsSegment(handle);
        if (!safeHandle.isEmpty()) {
            dirsToInspect.append(rootDir.filePath(QStringLiteral("@") + safeHandle));
        }
    }

    if (!channelId.trimmed().isEmpty()) {
        QString cid = channelId.trimmed();
        if (cid.startsWith(QLatin1Char('@'))) {
            cid.remove(0, 1);
        }
        const QString safeCid = FileSystem::sanitizeWindowsSegment(cid);
        if (!safeCid.isEmpty()) {
            dirsToInspect.append(rootDir.filePath(QStringLiteral("@") + safeCid));
        }
    }

    // Also inspect direct @* channel subdirectories inside outputRoot
    const QFileInfoList subDirs = rootDir.entryInfoList(
        QStringList{QStringLiteral("@*")}, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &sub : subDirs) {
        dirsToInspect.append(sub.absoluteFilePath());
    }

    QSet<QString> visitedDirs;
    for (const QString &d : dirsToInspect) {
        const QString cleanLower = QDir::cleanPath(d).toLower();
        if (visitedDirs.contains(cleanLower)) {
            continue;
        }
        visitedDirs.insert(cleanLower);

        const QDir dirObj(d);
        if (!dirObj.exists()) {
            continue;
        }
        collectIdsFromArchiveFile(dirObj.filePath(QStringLiteral("downloaded.txt")), ids);
        collectIdsFromArchiveFile(dirObj.filePath(QStringLiteral("archive.txt")), ids);
        collectIdsFromExistingMediaFiles(d, ids);
    }

    return ids;
}

bool ArchiveRepository::contains(const QString &outputRoot, const QString &videoId)
{
    const QString cleanId = videoId.trimmed();
    if (cleanId.isEmpty()) {
        return false;
    }
    return loadArchivedIds(outputRoot).contains(cleanId);
}

bool ArchiveRepository::record(const QString &outputRoot,
                               const QString &videoId,
                               const QString &targetDirectory)
{
    const QString cleanId = videoId.trimmed();
    if (cleanId.isEmpty() || outputRoot.trimmed().isEmpty()) {
        return false;
    }

    if (loadArchivedIds(outputRoot).contains(cleanId)) {
        return true;
    }

    const QString writePath = resolveWritableArchivePath(outputRoot, targetDirectory);
    if (writePath.isEmpty()) {
        return false;
    }

    const QFileInfo fi(writePath);
    QDir parentDir(fi.absolutePath());
    if (!parentDir.exists() && !parentDir.mkpath(QStringLiteral("."))) {
        return false;
    }

    QFile file(writePath);
    if (!file.open(QIODevice::Append | QIODevice::Text)) {
        return false;
    }

    QTextStream out(&file);
    out << "tiktok " << cleanId << "\n";
    return true;
}
