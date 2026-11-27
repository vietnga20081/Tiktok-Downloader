#pragma once

#include "core/ScanTypes.h"
#include "core/VideoItem.h"

#include <QByteArray>
#include <QList>
#include <QString>

struct JsonScanParseResult {
    bool ok{false};
    QString errorMessage;
    QString channelId;
    QString uploader;
    QList<VideoItem> videos;
    int rawEntryCount{0};
    int skippedDuplicates{0};
    int skippedInvalidEntries{0};
};

class JsonParser final
{
public:
    static TikTokUrlValidation validateTikTokUrl(const QString &rawInput);
    static bool isValidChannelIdentifier(const QString &rawChannelId);
    static QString sanitizeLogText(const QString &rawText);
    static QString canonicalizeVideoUrl(const QString &url);

    static JsonScanParseResult parseScanJson(const QByteArray &jsonBytes,
                                             int maxItems = 500);
};
