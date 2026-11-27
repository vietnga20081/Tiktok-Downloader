#pragma once

#include "core/ProgressInfo.h"

#include <QString>

struct ParsedOutputEvent {
    enum class Type {
        Unrecognized,
        Progress,
        Destination,
        AlreadyDownloaded,
        ArchiveSkipped
    };

    Type type{Type::Unrecognized};
    ProgressInfo progress;
    QString filePath;
};

class ProgressParser final
{
public:
    static ParsedOutputEvent parseLine(const QString &rawLine);
    static double parseSizeWithUnit(double number, const QString &unit);
    static int parseEtaString(const QString &etaText);
};
