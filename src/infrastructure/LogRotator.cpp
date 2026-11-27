#include "infrastructure/LogRotator.h"
#include "infrastructure/JsonParser.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

LogRotator::LogRotator(const QString &logFilePath, qint64 maxFileBytes, int maxBackups)
    : m_logFilePath(logFilePath.trimmed().isEmpty() ? defaultLogFilePath() : logFilePath.trimmed())
    , m_maxFileBytes(qMax<qint64>(256, maxFileBytes))
    , m_maxBackups(qBound(1, maxBackups, 20))
{
}

QString LogRotator::defaultLogFilePath()
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(appData).filePath(QStringLiteral("TikTokDownloader/logs/tiktok_downloader.log"));
}

void LogRotator::setLogFilePath(const QString &logFilePath)
{
    m_logFilePath = logFilePath.trimmed();
}

QString LogRotator::logFilePath() const
{
    return m_logFilePath;
}

QString LogRotator::logDirectory() const
{
    return QFileInfo(m_logFilePath).absolutePath();
}

void LogRotator::setRotationPolicy(qint64 maxFileBytes, int maxBackups)
{
    m_maxFileBytes = qMax<qint64>(256, maxFileBytes);
    m_maxBackups = qBound(1, maxBackups, 20);
}

void LogRotator::rotateIfNeeded(qint64 incomingBytes)
{
    const QFileInfo currentInfo(m_logFilePath);
    if (!currentInfo.exists()) {
        return;
    }
    if (currentInfo.size() + incomingBytes <= m_maxFileBytes) {
        return;
    }

    // Delete oldest backup: <log>.<maxBackups>
    const QString oldestPath = QString("%1.%2").arg(m_logFilePath).arg(m_maxBackups);
    if (QFile::exists(oldestPath)) {
        QFile::remove(oldestPath);
    }

    // Shift <log>.(i-1) -> <log>.i
    for (int i = m_maxBackups - 1; i >= 1; --i) {
        const QString src = QString("%1.%2").arg(m_logFilePath).arg(i);
        const QString dst = QString("%1.%2").arg(m_logFilePath).arg(i + 1);
        if (QFile::exists(src)) {
            QFile::remove(dst);
            QFile::rename(src, dst);
        }
    }

    // Move active <log> -> <log>.1
    const QString firstBackup = QString("%1.1").arg(m_logFilePath);
    QFile::remove(firstBackup);
    QFile::rename(m_logFilePath, firstBackup);
}

bool LogRotator::appendEntry(const QString &levelTag, const QString &rawMessage)
{
    if (m_logFilePath.isEmpty()) {
        return false;
    }

    const QFileInfo fi(m_logFilePath);
    QDir dir(fi.absolutePath());
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        return false;
    }

    const QString safeMsg = JsonParser::sanitizeLogText(rawMessage);
    const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    const QString formatted = QString("[%1] [%2] %3\n").arg(timestamp, levelTag, safeMsg);
    const QByteArray utf8Bytes = formatted.toUtf8();

    rotateIfNeeded(utf8Bytes.size());

    QFile logFile(m_logFilePath);
    if (!logFile.open(QIODevice::Append | QIODevice::WriteOnly)) {
        return false;
    }
    const qint64 written = logFile.write(utf8Bytes);
    logFile.flush();
    return written == utf8Bytes.size();
}
