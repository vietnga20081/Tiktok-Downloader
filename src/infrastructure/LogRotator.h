#pragma once

#include <QString>
#include <QtGlobal>

class LogRotator final
{
public:
    explicit LogRotator(const QString &logFilePath = QString(),
                        qint64 maxFileBytes = 1024 * 1024,
                        int maxBackups = 3);

    void setLogFilePath(const QString &logFilePath);
    QString logFilePath() const;
    QString logDirectory() const;

    void setRotationPolicy(qint64 maxFileBytes, int maxBackups);

    bool appendEntry(const QString &levelTag, const QString &rawMessage);

    static QString defaultLogFilePath();

private:
    void rotateIfNeeded(qint64 incomingBytes);

    QString m_logFilePath;
    qint64 m_maxFileBytes{1024 * 1024};
    int m_maxBackups{3};
};
