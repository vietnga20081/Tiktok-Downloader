#pragma once

#include <QString>
#include <QtGlobal>

struct ProgressInfo {
    double percent{0.0};
    qint64 downloadedBytes{0};
    qint64 totalBytes{0};
    double speedBytesPerSecond{0.0};
    int etaSeconds{-1};

    static QString formatSpeed(double bytesPerSecond)
    {
        if (bytesPerSecond <= 0.0) {
            return QStringLiteral("--");
        }
        constexpr double kKiB = 1024.0;
        constexpr double kMiB = 1024.0 * 1024.0;
        constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

        if (bytesPerSecond >= kGiB) {
            return QString("%1 GiB/s").arg(bytesPerSecond / kGiB, 0, 'f', 2);
        }
        if (bytesPerSecond >= kMiB) {
            return QString("%1 MiB/s").arg(bytesPerSecond / kMiB, 0, 'f', 2);
        }
        if (bytesPerSecond >= kKiB) {
            return QString("%1 KiB/s").arg(bytesPerSecond / kKiB, 0, 'f', 1);
        }
        return QString("%1 B/s").arg(qRound64(bytesPerSecond));
    }

    static QString formatDurationSeconds(qint64 totalSeconds)
    {
        if (totalSeconds < 0) {
            return QStringLiteral("--");
        }
        const qint64 hours = totalSeconds / 3600;
        const qint64 mins = (totalSeconds % 3600) / 60;
        const qint64 secs = totalSeconds % 60;
        if (hours > 0) {
            return QString("%1:%2:%3")
                .arg(hours, 2, 10, QLatin1Char('0'))
                .arg(mins, 2, 10, QLatin1Char('0'))
                .arg(secs, 2, 10, QLatin1Char('0'));
        }
        return QString("%1:%2")
            .arg(mins, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }
};
