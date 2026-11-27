#pragma once

#include <QSet>
#include <QString>

class ArchiveRepository final
{
public:
    static QString archiveFilePath(const QString &outputRoot);
    static QString resolveWritableArchivePath(const QString &outputRoot,
                                              const QString &targetDirectory);

    static bool contains(const QString &outputRoot, const QString &videoId);
    static QSet<QString> loadArchivedIds(const QString &outputRoot,
                                         const QString &uploader = QString(),
                                         const QString &channelId = QString());

    static bool record(const QString &outputRoot,
                       const QString &videoId,
                       const QString &targetDirectory = QString());
};
