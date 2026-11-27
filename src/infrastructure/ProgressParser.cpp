#include "infrastructure/ProgressParser.h"

#include <QRegularExpression>
#include <QStringList>
#include <QtGlobal>

double ProgressParser::parseSizeWithUnit(double number, const QString &unit)
{
    if (number < 0.0) {
        return 0.0;
    }
    const QString u = unit.trimmed();
    if (u.isEmpty() || u.compare(QLatin1String("B"), Qt::CaseInsensitive) == 0) {
        return number;
    }
    if (u.compare(QLatin1String("KiB"), Qt::CaseInsensitive) == 0) {
        return number * 1024.0;
    }
    if (u.compare(QLatin1String("MiB"), Qt::CaseInsensitive) == 0) {
        return number * 1024.0 * 1024.0;
    }
    if (u.compare(QLatin1String("GiB"), Qt::CaseInsensitive) == 0) {
        return number * 1024.0 * 1024.0 * 1024.0;
    }
    if (u.compare(QLatin1String("TiB"), Qt::CaseInsensitive) == 0) {
        return number * 1024.0 * 1024.0 * 1024.0 * 1024.0;
    }
    if (u.compare(QLatin1String("KB"), Qt::CaseInsensitive) == 0) {
        return number * 1000.0;
    }
    if (u.compare(QLatin1String("MB"), Qt::CaseInsensitive) == 0) {
        return number * 1000.0 * 1000.0;
    }
    if (u.compare(QLatin1String("GB"), Qt::CaseInsensitive) == 0) {
        return number * 1000.0 * 1000.0 * 1000.0;
    }
    if (u.compare(QLatin1String("TB"), Qt::CaseInsensitive) == 0) {
        return number * 1000.0 * 1000.0 * 1000.0 * 1000.0;
    }
    return number;
}

int ProgressParser::parseEtaString(const QString &etaText)
{
    const QString clean = etaText.trimmed();
    if (clean.isEmpty() || clean.compare(QLatin1String("Unknown"), Qt::CaseInsensitive) == 0
        || clean == QLatin1String("NA")) {
        return -1;
    }

    const QStringList parts = clean.split(QLatin1Char(':'));
    if (parts.size() == 2) {
        bool okM = false;
        bool okS = false;
        const int mins = parts[0].toInt(&okM);
        const int secs = parts[1].toInt(&okS);
        if (okM && okS && mins >= 0 && secs >= 0) {
            return mins * 60 + secs;
        }
    } else if (parts.size() == 3) {
        bool okH = false;
        bool okM = false;
        bool okS = false;
        const int hours = parts[0].toInt(&okH);
        const int mins = parts[1].toInt(&okM);
        const int secs = parts[2].toInt(&okS);
        if (okH && okM && okS && hours >= 0 && mins >= 0 && secs >= 0) {
            return hours * 3600 + mins * 60 + secs;
        }
    }

    return -1;
}

ParsedOutputEvent ProgressParser::parseLine(const QString &rawLine)
{
    ParsedOutputEvent ev;
    const QString line = rawLine.trimmed();
    if (line.isEmpty()) {
        return ev;
    }

    // 1. Archive skip line
    if (line.contains(QLatin1String("has already been recorded in the archive"), Qt::CaseInsensitive)) {
        ev.type = ParsedOutputEvent::Type::ArchiveSkipped;
        ev.progress.percent = 100.0;
        ev.progress.etaSeconds = 0;
        return ev;
    }

    // 2. Destination path: [download] Destination: <path>
    static const QRegularExpression destRe(
        QStringLiteral(R"re(^\[download\]\s+Destination:\s+(.+)$)re"));
    const QRegularExpressionMatch destMatch = destRe.match(line);
    if (destMatch.hasMatch()) {
        ev.type = ParsedOutputEvent::Type::Destination;
        ev.filePath = destMatch.captured(1).trimmed();
        return ev;
    }

    // 3. Merger output path: [Merger] Merging formats into "<path>"
    static const QRegularExpression mergerRe(
        QStringLiteral(R"re(^\[Merger\]\s+Merging formats into\s+"(.+)"$)re"));
    const QRegularExpressionMatch mergerMatch = mergerRe.match(line);
    if (mergerMatch.hasMatch()) {
        ev.type = ParsedOutputEvent::Type::Destination;
        ev.filePath = mergerMatch.captured(1).trimmed();
        return ev;
    }

    // 4. MoveFiles output path: [MoveFiles] Moving file "..." to "<path>"
    static const QRegularExpression moveRe(
        QStringLiteral(R"re(^\[MoveFiles\]\s+Moving file\s+".+"\s+to\s+"(.+)"$)re"));
    const QRegularExpressionMatch moveMatch = moveRe.match(line);
    if (moveMatch.hasMatch()) {
        ev.type = ParsedOutputEvent::Type::Destination;
        ev.filePath = moveMatch.captured(1).trimmed();
        return ev;
    }

    // 5. Already downloaded line: [download] <path> has already been downloaded
    static const QRegularExpression alreadyRe(
        QStringLiteral(R"re(^\[download\]\s+(.+)\s+has already been downloaded(?:\s+and merged)?$)re"));
    const QRegularExpressionMatch alreadyMatch = alreadyRe.match(line);
    if (alreadyMatch.hasMatch()) {
        ev.type = ParsedOutputEvent::Type::AlreadyDownloaded;
        ev.filePath = alreadyMatch.captured(1).trimmed();
        ev.progress.percent = 100.0;
        ev.progress.etaSeconds = 0;
        return ev;
    }

    // 6. Standard yt-dlp progress line:
    // [download]  45.3% of ~ 12.40MiB at 2.15MiB/s ETA 00:03
    // [download] 100% of 12.40MiB in 00:05 at 2.48MiB/s
    static const QRegularExpression progressRe(
        QStringLiteral(
            R"re(^\[download\]\s+(\d+(?:\.\d+)?)%(?:\s+of\s+~?\s*(?:([0-9.]+)\s*([KMGTP]?i?B|B)|Unknown(?:\s*B)?))?(?:\s+in\s+[0-9:]+)?(?:\s+at\s+(?:([0-9.]+)\s*([KMGTP]?i?B|B)/s|Unknown(?:\s*B/s)?))?(?:\s+ETA\s+([0-9:]+|Unknown))?)re"),
        QRegularExpression::CaseInsensitiveOption);

    const QRegularExpressionMatch progMatch = progressRe.match(line);
    if (progMatch.hasMatch()) {
        ev.type = ParsedOutputEvent::Type::Progress;

        const double rawPercent = progMatch.captured(1).toDouble();
        ev.progress.percent = qBound(0.0, rawPercent, 100.0);

        const QString sizeStr = progMatch.captured(2);
        const QString sizeUnit = progMatch.captured(3);
        if (!sizeStr.isEmpty()) {
            const double total = parseSizeWithUnit(sizeStr.toDouble(), sizeUnit);
            ev.progress.totalBytes = qRound64(total);
            ev.progress.downloadedBytes = qRound64(total * (ev.progress.percent / 100.0));
        }

        const QString speedStr = progMatch.captured(4);
        const QString speedUnit = progMatch.captured(5);
        if (!speedStr.isEmpty()) {
            ev.progress.speedBytesPerSecond = parseSizeWithUnit(speedStr.toDouble(), speedUnit);
        }

        const QString etaStr = progMatch.captured(6);
        if (!etaStr.isEmpty()) {
            ev.progress.etaSeconds = parseEtaString(etaStr);
        } else if (ev.progress.percent >= 100.0) {
            ev.progress.etaSeconds = 0;
        }

        return ev;
    }

    return ev;
}
