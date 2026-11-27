#pragma once

#include "core/DownloadOptions.h"
#include "core/VideoItem.h"

#include <QString>

struct ResolvedOutputSpec {
    bool ok{false};
    QString targetDirectory;
    QString outputTemplate;
    QString errorMessage;
};

class FileSystem final
{
public:
    static QString sanitizeWindowsSegment(const QString &rawName);
    static bool isPathInsideRoot(const QString &rootDir, const QString &candidatePath);
    static bool ensureDirectoryExists(const QString &dirPath, QString *errorOut = nullptr);

    static ResolvedOutputSpec prepareTaskOutput(const DownloadOptions &options,
                                                const VideoItem &video);

    static QString verifyFinalOutputFile(const QString &capturedPath,
                                         const QString &targetDir,
                                         const QString &videoId);

    static bool hasPartFileForVideo(const QString &targetDir,
                                    const QString &capturedPath,
                                    const QString &videoId);
};
