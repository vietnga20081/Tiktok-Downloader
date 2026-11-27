#include "infrastructure/FileSystem.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

QString FileSystem::sanitizeWindowsSegment(const QString &rawName)
{
    QString clean = rawName.trimmed();
    if (clean.isEmpty()) {
        return QString();
    }

    // Replace forbidden Windows filename characters and ASCII control chars
    static const QRegularExpression forbiddenRe(QStringLiteral(R"([<>:"/\\|?*\x00-\x1F])"));
    clean.replace(forbiddenRe, QStringLiteral("_"));

    // Collapse repeated underscores/spaces and strip trailing dots/spaces (Windows rule)
    while (clean.endsWith(QLatin1Char('.')) || clean.endsWith(QLatin1Char(' '))) {
        clean.chop(1);
    }

    if (clean == QLatin1String(".") || clean == QLatin1String("..")) {
        clean.clear();
    }

    // Guard Windows reserved device names (CON, PRN, AUX, NUL, COM1..9, LPT1..9)
    static const QSet<QString> reservedNames = {
        QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"), QStringLiteral("NUL"),
        QStringLiteral("COM1"), QStringLiteral("COM2"), QStringLiteral("COM3"),
        QStringLiteral("COM4"), QStringLiteral("COM5"), QStringLiteral("COM6"),
        QStringLiteral("COM7"), QStringLiteral("COM8"), QStringLiteral("COM9"),
        QStringLiteral("LPT1"), QStringLiteral("LPT2"), QStringLiteral("LPT3"),
        QStringLiteral("LPT4"), QStringLiteral("LPT5"), QStringLiteral("LPT6"),
        QStringLiteral("LPT7"), QStringLiteral("LPT8"), QStringLiteral("LPT9")
    };

    const QString baseUpper = clean.section(QLatin1Char('.'), 0, 0).toUpper();
    if (reservedNames.contains(baseUpper)) {
        clean.prepend(QLatin1Char('_'));
    }

    if (clean.size() > 80) {
        clean = clean.left(80).trimmed();
        while (clean.endsWith(QLatin1Char('.')) || clean.endsWith(QLatin1Char(' '))) {
            clean.chop(1);
        }
    }

    return clean;
}

bool FileSystem::isPathInsideRoot(const QString &rootDir, const QString &candidatePath)
{
    if (rootDir.trimmed().isEmpty() || candidatePath.trimmed().isEmpty()) {
        return false;
    }

    QString absRoot = QDir::cleanPath(QFileInfo(rootDir).absoluteFilePath());
    QString absCandidate = QDir::cleanPath(QFileInfo(candidatePath).absoluteFilePath());

#ifdef _WIN32
    absRoot = absRoot.toLower();
    absCandidate = absCandidate.toLower();
#endif

    if (absCandidate == absRoot) {
        return true;
    }

    if (!absRoot.endsWith(QLatin1Char('/'))) {
        absRoot.append(QLatin1Char('/'));
    }
    return absCandidate.startsWith(absRoot);
}

bool FileSystem::ensureDirectoryExists(const QString &dirPath, QString *errorOut)
{
    if (dirPath.trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Đường dẫn thư mục đầu ra đang trống.");
        }
        return false;
    }

    QDir dir(dirPath);
    if (dir.exists()) {
        return true;
    }
    if (!dir.mkpath(QStringLiteral("."))) {
        if (errorOut) {
            *errorOut = QString("Không thể tạo thư mục lưu: %1")
                            .arg(QDir::toNativeSeparators(dirPath));
        }
        return false;
    }
    return true;
}

ResolvedOutputSpec FileSystem::prepareTaskOutput(const DownloadOptions &options,
                                                 const VideoItem &video)
{
    ResolvedOutputSpec spec;
    const QString rootTrimmed = options.outputRoot.trimmed();
    if (rootTrimmed.isEmpty()) {
        spec.errorMessage = QStringLiteral("Chưa chọn thư mục lưu đầu ra.");
        return spec;
    }

    const QString absRoot = QFileInfo(rootTrimmed).absoluteFilePath();
    if (!ensureDirectoryExists(absRoot, &spec.errorMessage)) {
        return spec;
    }

    QString targetDir = absRoot;
    bool dynamicChannelSubfolder = false;

    const bool rootAlreadyChannelFolder = QDir(absRoot).dirName().startsWith(QLatin1Char('@'));

    if (options.createChannelFolder && !rootAlreadyChannelFolder) {
        QString rawUploader = video.uploader.trimmed();
        if (rawUploader.startsWith(QLatin1Char('@'))) {
            rawUploader.remove(0, 1);
        }
        const QString safeUploader = sanitizeWindowsSegment(rawUploader);
        if (!safeUploader.isEmpty() && safeUploader != QLatin1String("NA")) {
            const QString channelSubdir = QDir(absRoot).filePath(QStringLiteral("@") + safeUploader);
            if (!isPathInsideRoot(absRoot, channelSubdir)) {
                spec.errorMessage = QStringLiteral("Tên thư mục kênh vượt ra ngoài thư mục lưu đã chọn.");
                return spec;
            }
            if (!ensureDirectoryExists(channelSubdir, &spec.errorMessage)) {
                return spec;
            }
            targetDir = channelSubdir;
        } else {
            // Uploader unknown prior to extraction (e.g. fallback short URL): let yt-dlp create @uploader
            dynamicChannelSubfolder = true;
        }
    }

    // Output template: upload date + shortened Unicode title + video ID + ext
    const QString filePattern = QStringLiteral("%(upload_date|NA)s_%(title).60s_%(id)s.%(ext)s");
    if (dynamicChannelSubfolder) {
        spec.outputTemplate = QDir::toNativeSeparators(
            QDir(targetDir).filePath(QStringLiteral("@%(uploader|unknown)s/") + filePattern));
    } else {
        spec.outputTemplate = QDir::toNativeSeparators(
            QDir(targetDir).filePath(filePattern));
    }

    spec.targetDirectory = targetDir;
    spec.ok = true;
    return spec;
}

QString FileSystem::verifyFinalOutputFile(const QString &capturedPath,
                                          const QString &targetDir,
                                          const QString &videoId)
{
    auto isValidCompletedFile = [](const QFileInfo &fi) -> bool {
        if (!fi.exists() || !fi.isFile() || fi.size() <= 0) {
            return false;
        }
        const QString nameLower = fi.fileName().toLower();
        return !nameLower.endsWith(QLatin1String(".part"))
               && !nameLower.endsWith(QLatin1String(".ytdl"))
               && !nameLower.endsWith(QLatin1String(".temp"));
    };

    if (!capturedPath.trimmed().isEmpty()) {
        const QFileInfo directInfo(capturedPath.trimmed());
        if (isValidCompletedFile(directInfo)) {
            return directInfo.absoluteFilePath();
        }
    }

    // Fallback lookup by videoId inside targetDir (including 1-level @channel subdirectories)
    if (!targetDir.trimmed().isEmpty() && !videoId.trimmed().isEmpty()) {
        QDirIterator it(targetDir,
                        QDir::Files | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QFileInfo fi = it.fileInfo();
            if (fi.fileName().contains(videoId) && isValidCompletedFile(fi)) {
                return fi.absoluteFilePath();
            }
        }
    }

    return QString();
}

bool FileSystem::hasPartFileForVideo(const QString &targetDir,
                                     const QString &capturedPath,
                                     const QString &videoId)
{
    if (!capturedPath.trimmed().isEmpty()) {
        const QFileInfo partCandidate(capturedPath.trimmed() + QStringLiteral(".part"));
        if (partCandidate.exists() && partCandidate.isFile()) {
            return true;
        }
        if (capturedPath.trimmed().endsWith(QLatin1String(".part"), Qt::CaseInsensitive)
            && QFileInfo::exists(capturedPath.trimmed())) {
            return true;
        }
    }

    if (!targetDir.trimmed().isEmpty()) {
        QDirIterator it(targetDir,
                        QStringList{QStringLiteral("*.part")},
                        QDir::Files | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            if (videoId.trimmed().isEmpty() || it.fileName().contains(videoId)) {
                return true;
            }
        }
    }

    return false;
}
