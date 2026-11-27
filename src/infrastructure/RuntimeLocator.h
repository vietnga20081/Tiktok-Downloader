#pragma once

#include <QString>
#include <QStringList>

struct BinaryLocation {
    bool found{false};
    QString executablePath;
    QString sourceDescription;
    QStringList searchedLocations;
};

class RuntimeLocator final
{
public:
    RuntimeLocator() = default;

    void setYtDlpOverride(const QString &customPath);
    QString ytDlpOverride() const;

    void setFfmpegOverride(const QString &customPath);
    QString ffmpegOverride() const;

    BinaryLocation locateYtDlp() const;
    BinaryLocation locateFfmpeg() const;

    static QString runtimeCacheDir();

private:
    static BinaryLocation locateHelper(const QString &baseName,
                                       const QString &overridePath);
    static bool isUsableExecutable(const QString &filePath);

    QString m_ytDlpOverride;
    QString m_ffmpegOverride;
};
