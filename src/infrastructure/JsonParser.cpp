#include "infrastructure/JsonParser.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>
#include <QUrl>

namespace {

QString jsonValueToTrimmedString(const QJsonValue &val)
{
    if (val.isString()) {
        return val.toString().trimmed();
    }
    if (val.isDouble()) {
        const qint64 intVal = static_cast<qint64>(val.toDouble());
        return QString::number(intVal);
    }
    return QString();
}

QString extractVideoIdFromUrlString(const QString &url)
{
    static const QRegularExpression reVideo(
        QStringLiteral(R"(/(?:video|photo|v)/(\d{8,25}))"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = reVideo.match(url);
    return match.hasMatch() ? match.captured(1) : QString();
}

bool isSafeHttpUrl(const QString &urlStr)
{
    const QUrl url(urlStr, QUrl::StrictMode);
    if (!url.isValid()) {
        return false;
    }
    const QString scheme = url.scheme().toLower();
    return (scheme == QLatin1String("https") || scheme == QLatin1String("http"))
           && !url.host().isEmpty();
}

void collectEntriesFromObject(const QJsonObject &obj,
                              int depth,
                              int maxItems,
                              const QString &parentUploader,
                              QSet<QString> &seenIds,
                              QSet<QString> &seenUrls,
                              JsonScanParseResult &out)
{
    if (depth > 4 || out.videos.size() >= maxItems) {
        return;
    }

    const QString objChannelId = jsonValueToTrimmedString(obj.value(QStringLiteral("channel_id")));
    if (out.channelId.isEmpty() && !objChannelId.isEmpty()
        && objChannelId != QLatin1String("NA") && objChannelId != QLatin1String("None")) {
        out.channelId = objChannelId;
    }

    QString currentUploader = jsonValueToTrimmedString(obj.value(QStringLiteral("uploader")));
    if (currentUploader.isEmpty()) {
        currentUploader = jsonValueToTrimmedString(obj.value(QStringLiteral("channel")));
    }
    if (currentUploader.isEmpty()) {
        currentUploader = jsonValueToTrimmedString(obj.value(QStringLiteral("uploader_id")));
    }
    if (currentUploader.isEmpty()) {
        currentUploader = parentUploader;
    }
    if (out.uploader.isEmpty() && !currentUploader.isEmpty()
        && currentUploader != QLatin1String("NA")) {
        out.uploader = currentUploader;
    }

    // Playlist node containing "entries"
    if (obj.contains(QStringLiteral("entries")) && obj.value(QStringLiteral("entries")).isArray()) {
        const QJsonArray entries = obj.value(QStringLiteral("entries")).toArray();
        for (const QJsonValue &entryVal : entries) {
            if (out.videos.size() >= maxItems) {
                break;
            }
            if (!entryVal.isObject()) {
                ++out.rawEntryCount;
                ++out.skippedInvalidEntries;
                continue;
            }
            collectEntriesFromObject(entryVal.toObject(), depth + 1, maxItems,
                                     currentUploader, seenIds, seenUrls, out);
        }
        return;
    }

    const QString typeField = jsonValueToTrimmedString(obj.value(QStringLiteral("_type")));
    if (typeField == QLatin1String("playlist") || typeField == QLatin1String("multi_video")) {
        return;
    }

    ++out.rawEntryCount;

    // Single video / flat-playlist item
    QString id = jsonValueToTrimmedString(obj.value(QStringLiteral("id")));

    QString webpageUrl = jsonValueToTrimmedString(obj.value(QStringLiteral("webpage_url")));
    if (webpageUrl.isEmpty() || !isSafeHttpUrl(webpageUrl)) {
        const QString rawUrlField = jsonValueToTrimmedString(obj.value(QStringLiteral("url")));
        if (isSafeHttpUrl(rawUrlField)) {
            webpageUrl = rawUrlField;
        }
    }
    if (webpageUrl.isEmpty() || !isSafeHttpUrl(webpageUrl)) {
        const QString origUrlField = jsonValueToTrimmedString(obj.value(QStringLiteral("original_url")));
        if (isSafeHttpUrl(origUrlField)) {
            webpageUrl = origUrlField;
        }
    }

    if (id.isEmpty() && !webpageUrl.isEmpty()) {
        id = extractVideoIdFromUrlString(webpageUrl);
    }

    // Synthesize standard TikTok URL if flat entry only provided numeric ID
    if (webpageUrl.isEmpty() && !id.isEmpty()) {
        static const QRegularExpression digitsOnly(QStringLiteral(R"(^\d{8,25}$)"));
        if (digitsOnly.match(id).hasMatch()) {
            QString cleanHandle = currentUploader;
            if (cleanHandle.startsWith(QLatin1Char('@'))) {
                cleanHandle.remove(0, 1);
            }
            if (!cleanHandle.isEmpty() && cleanHandle != QLatin1String("NA")) {
                webpageUrl = QString("https://www.tiktok.com/@%1/video/%2").arg(cleanHandle, id);
            } else {
                webpageUrl = QString("https://www.tiktok.com/video/%1").arg(id);
            }
        }
    }

    if (webpageUrl.isEmpty() || !isSafeHttpUrl(webpageUrl)) {
        ++out.skippedInvalidEntries;
        return;
    }

    // Replace @MS4wLjAB... secUid URLs with clean @uploader URLs when handle & numeric ID are known
    if (!id.isEmpty() && !currentUploader.isEmpty() && webpageUrl.contains(QLatin1String("/@MS4wLjAB"))) {
        static const QRegularExpression cleanHandleRe(QStringLiteral(R"(^@?[A-Za-z0-9._-]{2,64}$)"));
        static const QRegularExpression digitsIdRe(QStringLiteral(R"(^\d{8,25}$)"));
        if (cleanHandleRe.match(currentUploader).hasMatch() && digitsIdRe.match(id).hasMatch()) {
            const QString handleNoAt = currentUploader.startsWith(QLatin1Char('@'))
                ? currentUploader.mid(1)
                : currentUploader;
            if (!handleNoAt.startsWith(QLatin1String("MS4wLjAB"))) {
                webpageUrl = QString("https://www.tiktok.com/@%1/video/%2").arg(handleNoAt, id);
            }
        }
    }

    const QString canonicalUrl = JsonParser::canonicalizeVideoUrl(webpageUrl);
    if ((!id.isEmpty() && seenIds.contains(id)) || seenUrls.contains(canonicalUrl)) {
        ++out.skippedDuplicates;
        return;
    }

    if (!id.isEmpty()) {
        seenIds.insert(id);
    }
    seenUrls.insert(canonicalUrl);

    QString title = jsonValueToTrimmedString(obj.value(QStringLiteral("title")));
    if (title.isEmpty()) {
        title = jsonValueToTrimmedString(obj.value(QStringLiteral("fulltitle")));
    }

    // Prefer full first line of description when TikTok truncated title with "..."
    const QString rawDesc = jsonValueToTrimmedString(obj.value(QStringLiteral("description")));
    if (!rawDesc.isEmpty()) {
        const int nl = rawDesc.indexOf(QLatin1Char('\n'));
        const QString firstLineDesc = (nl > 0 ? rawDesc.left(nl) : rawDesc).trimmed().left(180);
        if (title.isEmpty() || (title.endsWith(QLatin1String("...")) && firstLineDesc.size() > title.size())) {
            title = firstLineDesc;
        }
    }

    if (title.isEmpty() || title == QLatin1String("NA")) {
        title = id.isEmpty()
            ? QStringLiteral("Video TikTok không tiêu đề")
            : QString("TikTok Video #%1").arg(id);
    }

    QString uploadDate = jsonValueToTrimmedString(obj.value(QStringLiteral("upload_date")));
    if (uploadDate.isEmpty() && obj.value(QStringLiteral("timestamp")).isDouble()) {
        const qint64 epochSecs = static_cast<qint64>(obj.value(QStringLiteral("timestamp")).toDouble());
        if (epochSecs > 0) {
            uploadDate = QDateTime::fromSecsSinceEpoch(epochSecs, QTimeZone::utc())
                             .toString(QStringLiteral("yyyyMMdd"));
        }
    }

    VideoItem item;
    item.id = id;
    item.title = title;
    item.webpageUrl = webpageUrl;
    item.uploader = currentUploader;
    item.uploadDate = uploadDate;
    if (obj.value(QStringLiteral("duration")).isDouble()) {
        item.durationSeconds = qMax(0, qRound(obj.value(QStringLiteral("duration")).toDouble()));
    }
    item.selected = true;
    item.isFallbackSingleUrl = false;

    out.videos.append(item);
}

} // namespace

TikTokUrlValidation JsonParser::validateTikTokUrl(const QString &rawInput)
{
    TikTokUrlValidation res;
    QString trimmed = rawInput.trimmed();
    if (trimmed.isEmpty()) {
        res.errorMessage = QStringLiteral("Đường dẫn TikTok đang trống.");
        return res;
    }

    // Reject option-like strings
    if (trimmed.startsWith(QLatin1Char('-'))) {
        res.errorMessage = QStringLiteral("Đường dẫn không hợp lệ.");
        return res;
    }

    // Handle @username shorthand
    static const QRegularExpression handleOnlyRe(QStringLiteral(R"(^@([A-Za-z0-9._-]{1,64})/?$)"));
    const QRegularExpressionMatch handleMatch = handleOnlyRe.match(trimmed);
    if (handleMatch.hasMatch()) {
        res.valid = true;
        res.isProfile = true;
        res.extractedHandle = handleMatch.captured(1);
        res.normalizedUrl = QString("https://www.tiktok.com/@%1").arg(res.extractedHandle);
        return res;
    }

    // Prepend https:// if user entered bare tiktok domain
    static const QRegularExpression bareDomainRe(
        QStringLiteral(R"(^(?:www\.|m\.|vt\.|vm\.)?tiktok\.com/.+)"),
        QRegularExpression::CaseInsensitiveOption);
    if (bareDomainRe.match(trimmed).hasMatch()) {
        trimmed.prepend(QStringLiteral("https://"));
    }

    const QUrl url(trimmed, QUrl::StrictMode);
    if (!url.isValid()) {
        res.errorMessage = QStringLiteral("Định dạng URL không hợp lệ.");
        return res;
    }

    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("https") && scheme != QLatin1String("http")) {
        res.errorMessage = QStringLiteral("Chỉ chấp nhận đường dẫn http:// hoặc https://.");
        return res;
    }

    const QString host = url.host().toLower();
    const bool isTikTokHost = (host == QLatin1String("tiktok.com")
                               || host.endsWith(QLatin1String(".tiktok.com")));
    if (!isTikTokHost) {
        res.errorMessage = QStringLiteral("Đường dẫn phải thuộc tên miền tiktok.com.");
        return res;
    }

    const QString path = url.path();
    if (path.isEmpty() || path == QLatin1String("/")) {
        res.errorMessage = QStringLiteral("URL TikTok thiếu đường dẫn video hoặc tên kênh (@username).");
        return res;
    }

    res.valid = true;
    res.normalizedUrl = url.toString(QUrl::RemoveFragment);

    static const QRegularExpression videoPathRe(
        QStringLiteral(R"(^/(?:@([A-Za-z0-9._-]+)/)?(?:video|photo|v)/(\d{8,25})(?:\.html)?/?$)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch videoMatch = videoPathRe.match(path);
    if (videoMatch.hasMatch()) {
        res.isSingleVideo = true;
        res.extractedHandle = videoMatch.captured(1);
        res.extractedVideoId = videoMatch.captured(2);
        return res;
    }

    // Short share links (vt.tiktok.com / vm.tiktok.com / tiktok.com/t/...)
    if (host == QLatin1String("vt.tiktok.com")
        || host == QLatin1String("vm.tiktok.com")
        || path.startsWith(QLatin1String("/t/"))) {
        res.isSingleVideo = true;
        return res;
    }

    static const QRegularExpression profilePathRe(
        QStringLiteral(R"(^/@([A-Za-z0-9._-]{1,64})/?$)"));
    const QRegularExpressionMatch profileMatch = profilePathRe.match(path);
    if (profileMatch.hasMatch()) {
        res.isProfile = true;
        res.extractedHandle = profileMatch.captured(1);
        return res;
    }

    // Other valid TikTok URLs (e.g., /@user/playlist/...) are still valid targets
    return res;
}

bool JsonParser::isValidChannelIdentifier(const QString &rawChannelId)
{
    const QString clean = rawChannelId.trimmed();
    if (clean.isEmpty() || clean.startsWith(QLatin1Char('-'))) {
        return false;
    }
    static const QRegularExpression channelRe(QStringLiteral(R"(^@?[A-Za-z0-9._-]{2,256}$)"));
    return channelRe.match(clean).hasMatch();
}

QString JsonParser::sanitizeLogText(const QString &rawText)
{
    if (rawText.isEmpty()) {
        return QString();
    }

    QString sanitized = rawText;

    static const QRegularExpression cookieHeaderRe(
        QStringLiteral(R"((?:Set-Cookie|Cookie)\s*:\s*[^\r\n]+)"),
        QRegularExpression::CaseInsensitiveOption);
    sanitized.replace(cookieHeaderRe, QStringLiteral("Cookie: [REDACTED]"));

    static const QRegularExpression bearerRe(
        QStringLiteral(R"(Bearer\s+[A-Za-z0-9._~+/=-]+)"),
        QRegularExpression::CaseInsensitiveOption);
    sanitized.replace(bearerRe, QStringLiteral("Bearer [REDACTED]"));

    static const QRegularExpression tokenParamRe(
        QStringLiteral(R"(((?:sessionid|sessionid_ss|sid_tt|uid_tt|odin_tt|passport_csrf_token|msToken|ttwid)\s*[=:]\s*)[^;\s"'&]+)"),
        QRegularExpression::CaseInsensitiveOption);
    sanitized.replace(tokenParamRe, QStringLiteral("\\1[REDACTED]"));

    return sanitized;
}

QString JsonParser::canonicalizeVideoUrl(const QString &url)
{
    const QUrl parsed(url.trimmed());
    if (!parsed.isValid()) {
        return url.trimmed().toLower();
    }
    QString host = parsed.host().toLower();
    if (host.startsWith(QLatin1String("www."))) {
        host.remove(0, 4);
    }
    QString path = parsed.path();
    while (path.endsWith(QLatin1Char('/')) && path.size() > 1) {
        path.chop(1);
    }
    return host + path;
}

JsonScanParseResult JsonParser::parseScanJson(const QByteArray &jsonBytes, int maxItems)
{
    JsonScanParseResult res;
    const int boundedLimit = qBound(1, maxItems, 5000);

    const QByteArray trimmed = jsonBytes.trimmed();
    if (trimmed.isEmpty()) {
        res.errorMessage = QStringLiteral("Dữ liệu JSON trả về từ yt-dlp bị rỗng.");
        return res;
    }

    QJsonParseError parseError{};
    QJsonDocument doc = QJsonDocument::fromJson(trimmed, &parseError);

    // Fallback: if non-JSON warning text preceded the JSON object on stdout
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        const qsizetype firstBrace = trimmed.indexOf('{');
        const qsizetype lastBrace = trimmed.lastIndexOf('}');
        if (firstBrace >= 0 && lastBrace > firstBrace) {
            const QByteArray sliced = trimmed.mid(firstBrace, lastBrace - firstBrace + 1);
            doc = QJsonDocument::fromJson(sliced, &parseError);
        }
    }

    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        res.errorMessage = QString("Không thể phân tích JSON từ yt-dlp: %1")
                               .arg(parseError.errorString());
        return res;
    }

    QSet<QString> seenIds;
    QSet<QString> seenUrls;
    collectEntriesFromObject(doc.object(), 0, boundedLimit, QString(), seenIds, seenUrls, res);
    res.ok = true;
    return res;
}
