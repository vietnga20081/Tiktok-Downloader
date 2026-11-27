#include "infrastructure/RuntimeLocator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

void RuntimeLocator::setYtDlpOverride(const QString &customPath)
{
    m_ytDlpOverride = customPath.trimmed();
}

QString RuntimeLocator::ytDlpOverride() const
{
    return m_ytDlpOverride;
}

void RuntimeLocator::setFfmpegOverride(const QString &customPath)
{
    m_ffmpegOverride = customPath.trimmed();
}

QString RuntimeLocator::ffmpegOverride() const
{
    return m_ffmpegOverride;
}

QString RuntimeLocator::runtimeCacheDir()
{
    const QString localAppData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString version = QCoreApplication::applicationVersion().isEmpty()
        ? QStringLiteral("1.0.0")
        : QCoreApplication::applicationVersion();
    return QDir(localAppData).filePath(QString("TikTokDownloader/runtime/%1").arg(version));
}

BinaryLocation RuntimeLocator::locateYtDlp() const
{
    return locateHelper(QStringLiteral("yt-dlp"), m_ytDlpOverride);
}

BinaryLocation RuntimeLocator::locateFfmpeg() const
{
    return locateHelper(QStringLiteral("ffmpeg"), m_ffmpegOverride);
}

BinaryLocation RuntimeLocator::locateHelper(const QString &baseName,
                                            const QString &overridePath)
{
    BinaryLocation result;

#ifdef Q_OS_WIN
    const QString binaryName = baseName + QStringLiteral(".exe");
#else
    const QString binaryName = baseName;
#endif

    // 1. Explicit override path
    if (!overridePath.isEmpty()) {
        result.searchedLocations.append(QDir::toNativeSeparators(overridePath));
        if (isUsableExecutable(overridePath)) {
            result.found = true;
            result.executablePath = QFileInfo(overridePath).absoluteFilePath();
            result.sourceDescription = QStringLiteral("đường dẫn cấu hình tùy chỉnh");
        }
        return result;
    }

    // 2. Application directory and bundled subdirectories (never depends on CWD)
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        const QStringList bundledCandidates = {
            QDir(appDir).filePath(binaryName),
            QDir(appDir).filePath("bin/" + binaryName),
            QDir(appDir).filePath("runtime/" + binaryName),
            QDir(appDir).filePath("tools/" + binaryName),
            // macOS .app bundle (Contents/MacOS/../Resources/runtime/<helper>)
            QDir::cleanPath(QDir(appDir).filePath("../Resources/runtime/" + binaryName)),
            QDir::cleanPath(QDir(appDir).filePath("../Resources/" + binaryName)),
            // Linux AppImage / FHS prefix (usr/bin/../lib/runtime/<helper>)
            QDir::cleanPath(QDir(appDir).filePath("../lib/runtime/" + binaryName)),
            QDir::cleanPath(QDir(appDir).filePath("../lib/tiktokdownloader/runtime/" + binaryName))
        };
        for (const QString &candidate : bundledCandidates) {
            result.searchedLocations.append(QDir::toNativeSeparators(candidate));
            if (isUsableExecutable(candidate)) {
                result.found = true;
                result.executablePath = QFileInfo(candidate).absoluteFilePath();
                result.sourceDescription = QStringLiteral("thư mục ứng dụng");
                return result;
            }
        }
    }

    // 3. Extracted runtime directory (%LOCALAPPDATA%/TikTokDownloader/runtime/<version>/)
    const QString extractedCandidate = QDir(runtimeCacheDir()).filePath(binaryName);
    result.searchedLocations.append(QDir::toNativeSeparators(extractedCandidate));
    if (isUsableExecutable(extractedCandidate)) {
        result.found = true;
        result.executablePath = QFileInfo(extractedCandidate).absoluteFilePath();
        result.sourceDescription = QStringLiteral("thư mục runtime giải nén");
        return result;
    }

    // 4. System PATH fallback
    const QString pathBinary = QStandardPaths::findExecutable(baseName);
    result.searchedLocations.append(QString("PATH hệ thống (%1)").arg(baseName));
    if (!pathBinary.isEmpty() && isUsableExecutable(pathBinary)) {
        result.found = true;
        result.executablePath = QFileInfo(pathBinary).absoluteFilePath();
        result.sourceDescription = QStringLiteral("PATH hệ thống");
        return result;
    }

    return result;
}

bool RuntimeLocator::isUsableExecutable(const QString &filePath)
{
    if (filePath.trimmed().isEmpty()) {
        return false;
    }
    const QFileInfo info(filePath);
    return info.exists() && info.isFile() && info.isReadable();
}
