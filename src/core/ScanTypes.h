#pragma once

#include "core/VideoItem.h"

#include <QList>
#include <QSet>
#include <QString>

enum class CookieBrowser {
    None,
    Chrome,
    Edge,
    Firefox,
    Safari
};

enum class ScanErrorCode {
    None,
    InvalidInput,
    BinaryNotFound,
    CookieAccessError,
    ProcessStartFailed,
    TimedOut,
    Cancelled,
    JsonParseError,
    BackendExitError,
    NoVideosFound
};

struct ScanRequest {
    QString rawUrl;
    QString manualChannelId;
    int maxVideos{20};
    CookieBrowser cookieBrowser{CookieBrowser::None};
    bool skipDownloaded{false};
    QString outputRoot;
    QSet<QString> excludedVideoIds;
    int resolveTimeoutMs{25000};
    int scanTimeoutMs{90000};
};

struct ScanResult {
    bool ok{false};
    ScanErrorCode errorCode{ScanErrorCode::None};
    QString userMessage;
    QString technicalDetail;
    QString resolvedChannelId;
    QString uploaderName;
    QList<VideoItem> videos;
    QList<VideoItem> archivedVideos;
    int skippedDuplicates{0};
    int skippedArchivedCount{0};
    int totalInspectedCount{0};
    bool reachedChannelEnd{false};
    bool usedSingleVideoFallback{false};
};

struct TikTokUrlValidation {
    bool valid{false};
    bool isSingleVideo{false};
    bool isProfile{false};
    QString normalizedUrl;
    QString extractedVideoId;
    QString extractedHandle;
    QString errorMessage;
};

inline QString cookieBrowserToCliName(CookieBrowser browser)
{
    switch (browser) {
    case CookieBrowser::None:
        return QString();
    case CookieBrowser::Chrome:
        return "chrome";
    case CookieBrowser::Edge:
        return "edge";
    case CookieBrowser::Firefox:
        return "firefox";
    case CookieBrowser::Safari:
        return "safari";
    }
    return QString();
}

inline QString cookieBrowserDisplayName(CookieBrowser browser)
{
    switch (browser) {
    case CookieBrowser::None:
        return "Không dùng cookies";
    case CookieBrowser::Chrome:
        return "Google Chrome";
    case CookieBrowser::Edge:
        return "Microsoft Edge";
    case CookieBrowser::Firefox:
        return "Mozilla Firefox";
    case CookieBrowser::Safari:
        return "Apple Safari";
    }
    return "Không dùng cookies";
}

inline CookieBrowser cookieBrowserFromKey(const QString &key)
{
    const QString clean = key.trimmed().toLower();
    if (clean == "chrome") {
        return CookieBrowser::Chrome;
    }
    if (clean == "edge") {
        return CookieBrowser::Edge;
    }
    if (clean == "firefox") {
        return CookieBrowser::Firefox;
    }
    if (clean == "safari") {
        return CookieBrowser::Safari;
    }
    return CookieBrowser::None;
}
