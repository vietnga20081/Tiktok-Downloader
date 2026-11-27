#include "services/SettingsService.h"
#include "services/AudioProcessingService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtGlobal>

AppSettings AppSettings::defaults()
{
    AppSettings s;
    s.outputRoot = QDir::toNativeSeparators(QDir::homePath() + QStringLiteral("/Videos/TikTok"));
    return s;
}

SettingsService::SettingsService(const QString &customFilePath)
    : m_filePath(customFilePath.trimmed().isEmpty()
                     ? defaultSettingsFilePath()
                     : customFilePath.trimmed())
{
}

QString SettingsService::defaultSettingsFilePath()
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(appData).filePath(QStringLiteral("TikTokDownloader/settings.json"));
}

QString SettingsService::settingsFilePath() const
{
    return m_filePath;
}

void SettingsService::setSettingsFilePath(const QString &filePath)
{
    m_filePath = filePath.trimmed();
}

AppSettings SettingsService::sanitizeAndValidate(const AppSettings &raw)
{
    AppSettings clean = raw;
    clean.schemaVersion = AppSettings::kCurrentSchemaVersion;

    if (clean.outputRoot.trimmed().isEmpty()) {
        clean.outputRoot = AppSettings::defaults().outputRoot;
    } else {
        clean.outputRoot = QDir::toNativeSeparators(clean.outputRoot.trimmed());
    }

    clean.lastUrl = clean.lastUrl.trimmed().left(2048);
    clean.lastChannelId = clean.lastChannelId.trimmed().left(256);
    clean.scanLimit = qBound(1, clean.scanLimit, 500);
    clean.noiseType = AudioProcessingService::normalizeNoiseType(clean.noiseType);
    clean.noiseAmplitude = AudioProcessingService::clampNoiseAmplitude(clean.noiseAmplitude);
    clean.customYtDlpPath = clean.customYtDlpPath.trimmed().left(1024);
    clean.customFfmpegPath = clean.customFfmpegPath.trimmed().left(1024);
    clean.windowWidth = qBound(900, clean.windowWidth, 7680);
    clean.windowHeight = qBound(600, clean.windowHeight, 4320);

    return clean;
}

QJsonObject SettingsService::migrateToCurrentSchema(const QJsonObject &rawObj,
                                                    bool *wasMigrated,
                                                    int *oldVersionOut)
{
    const int detectedVersion = rawObj.value(QStringLiteral("schemaVersion")).toInt(0);
    if (oldVersionOut) {
        *oldVersionOut = detectedVersion;
    }

    QJsonObject out = rawObj;

    // Never retain raw cookies, tokens, or auth credentials in settings JSON
    const QStringList forbiddenKeys = {
        QStringLiteral("cookies"), QStringLiteral("cookie_data"), QStringLiteral("raw_cookies"),
        QStringLiteral("sessionid"), QStringLiteral("sid_tt"), QStringLiteral("msToken"),
        QStringLiteral("token"), QStringLiteral("auth")
    };
    bool strippedSensitive = false;
    for (const QString &badKey : forbiddenKeys) {
        if (out.contains(badKey)) {
            out.remove(badKey);
            strippedSensitive = true;
        }
    }

    if (detectedVersion >= AppSettings::kCurrentSchemaVersion) {
        if (wasMigrated) {
            *wasMigrated = strippedSensitive;
        }
        return out;
    }

    // Migrate v0 / v1 legacy snake_case keys (e.g. from download.py or early config) -> v2 camelCase
    if (!out.contains(QStringLiteral("outputRoot")) && out.contains(QStringLiteral("output_dir"))) {
        out.insert(QStringLiteral("outputRoot"), out.take(QStringLiteral("output_dir")));
    }
    if (!out.contains(QStringLiteral("lastUrl")) && out.contains(QStringLiteral("url"))) {
        out.insert(QStringLiteral("lastUrl"), out.take(QStringLiteral("url")));
    }
    if (!out.contains(QStringLiteral("lastChannelId")) && out.contains(QStringLiteral("channel_id"))) {
        out.insert(QStringLiteral("lastChannelId"), out.take(QStringLiteral("channel_id")));
    }
    if (!out.contains(QStringLiteral("scanLimit")) && out.contains(QStringLiteral("limit"))) {
        out.insert(QStringLiteral("scanLimit"), out.take(QStringLiteral("limit")));
    }
    if (!out.contains(QStringLiteral("cookieBrowser")) && out.contains(QStringLiteral("browser_cookie"))) {
        out.insert(QStringLiteral("cookieBrowser"), out.take(QStringLiteral("browser_cookie")));
    }
    if (!out.contains(QStringLiteral("createChannelFolder")) && out.contains(QStringLiteral("make_user_folder"))) {
        out.insert(QStringLiteral("createChannelFolder"), out.take(QStringLiteral("make_user_folder")));
    }
    if (!out.contains(QStringLiteral("archiveEnabled")) && out.contains(QStringLiteral("use_archive"))) {
        out.insert(QStringLiteral("archiveEnabled"), out.take(QStringLiteral("use_archive")));
    }
    if (!out.contains(QStringLiteral("audioNoiseEnabled")) && out.contains(QStringLiteral("add_noise"))) {
        out.insert(QStringLiteral("audioNoiseEnabled"), out.take(QStringLiteral("add_noise")));
    }
    if (!out.contains(QStringLiteral("noiseType")) && out.contains(QStringLiteral("noise_color"))) {
        out.insert(QStringLiteral("noiseType"), out.take(QStringLiteral("noise_color")));
    }
    if (!out.contains(QStringLiteral("noiseAmplitude")) && out.contains(QStringLiteral("noise_level"))) {
        const double rawLevel = out.take(QStringLiteral("noise_level")).toDouble(0.03);
        // If legacy v1 stored slider integer [1..150], convert to [0.001..0.150]
        const double normalizedAmp = (rawLevel > 1.0) ? (rawLevel / 1000.0) : rawLevel;
        out.insert(QStringLiteral("noiseAmplitude"), normalizedAmp);
    }
    if (!out.contains(QStringLiteral("darkMode")) && out.contains(QStringLiteral("theme"))) {
        const QString themeStr = out.take(QStringLiteral("theme")).toString().trimmed().toLower();
        out.insert(QStringLiteral("darkMode"), themeStr == QLatin1String("dark"));
    }

    out.insert(QStringLiteral("schemaVersion"), AppSettings::kCurrentSchemaVersion);
    if (wasMigrated) {
        *wasMigrated = true;
    }
    return out;
}

SettingsLoadResult SettingsService::load() const
{
    SettingsLoadResult res;
    res.settings = AppSettings::defaults();

    QFile file(m_filePath);
    if (!file.exists()) {
        return res;
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        res.warningMessage = QStringLiteral("Không thể mở file cấu hình; sử dụng cấu hình mặc định.");
        return res;
    }

    const QByteArray rawBytes = file.readAll();
    file.close();

    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(rawBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        res.warningMessage = QStringLiteral(
            "File cấu hình bị hỏng định dạng JSON; đã khôi phục về mặc định an toàn.");
        return res;
    }

    bool migrated = false;
    int oldVer = 0;
    const QJsonObject obj = migrateToCurrentSchema(doc.object(), &migrated, &oldVer);

    AppSettings loaded = AppSettings::defaults();
    loaded.schemaVersion = AppSettings::kCurrentSchemaVersion;
    loaded.outputRoot = obj.value(QStringLiteral("outputRoot")).toString(loaded.outputRoot);
    loaded.lastUrl = obj.value(QStringLiteral("lastUrl")).toString();
    loaded.lastChannelId = obj.value(QStringLiteral("lastChannelId")).toString();
    loaded.scanLimit = obj.value(QStringLiteral("scanLimit")).toInt(loaded.scanLimit);
    loaded.cookieBrowser = cookieBrowserFromKey(
        obj.value(QStringLiteral("cookieBrowser")).toString(QStringLiteral("none")));
    loaded.createChannelFolder = obj.value(QStringLiteral("createChannelFolder"))
                                     .toBool(loaded.createChannelFolder);
    loaded.archiveEnabled = obj.value(QStringLiteral("archiveEnabled"))
                                .toBool(loaded.archiveEnabled);
    loaded.audioNoiseEnabled = obj.value(QStringLiteral("audioNoiseEnabled"))
                                   .toBool(loaded.audioNoiseEnabled);
    loaded.noiseType = obj.value(QStringLiteral("noiseType")).toString(loaded.noiseType);
    loaded.noiseAmplitude = obj.value(QStringLiteral("noiseAmplitude"))
                                .toDouble(loaded.noiseAmplitude);
    loaded.customYtDlpPath = obj.value(QStringLiteral("customYtDlpPath")).toString();
    loaded.customFfmpegPath = obj.value(QStringLiteral("customFfmpegPath")).toString();
    loaded.darkMode = obj.value(QStringLiteral("darkMode")).toBool(loaded.darkMode);
    loaded.windowWidth = obj.value(QStringLiteral("windowWidth")).toInt(loaded.windowWidth);
    loaded.windowHeight = obj.value(QStringLiteral("windowHeight")).toInt(loaded.windowHeight);

    res.loadedFromDisk = true;
    res.migrated = migrated;
    res.previousSchemaVersion = oldVer;
    res.settings = sanitizeAndValidate(loaded);

    if (migrated) {
        save(res.settings);
    }

    return res;
}

bool SettingsService::save(const AppSettings &settings, QString *errorOut) const
{
    if (m_filePath.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Đường dẫn lưu cấu hình đang trống.");
        }
        return false;
    }

    const AppSettings clean = sanitizeAndValidate(settings);
    const QFileInfo fi(m_filePath);
    QDir dir(fi.absolutePath());
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (errorOut) {
            *errorOut = QStringLiteral("Không thể tạo thư mục cấu hình.");
        }
        return false;
    }

    const QString cookieKey = clean.cookieBrowser == CookieBrowser::None
        ? QStringLiteral("none")
        : cookieBrowserToCliName(clean.cookieBrowser);

    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), AppSettings::kCurrentSchemaVersion);
    obj.insert(QStringLiteral("outputRoot"), clean.outputRoot);
    obj.insert(QStringLiteral("lastUrl"), clean.lastUrl);
    obj.insert(QStringLiteral("lastChannelId"), clean.lastChannelId);
    obj.insert(QStringLiteral("scanLimit"), clean.scanLimit);
    obj.insert(QStringLiteral("cookieBrowser"), cookieKey);
    obj.insert(QStringLiteral("createChannelFolder"), clean.createChannelFolder);
    obj.insert(QStringLiteral("archiveEnabled"), clean.archiveEnabled);
    obj.insert(QStringLiteral("audioNoiseEnabled"), clean.audioNoiseEnabled);
    obj.insert(QStringLiteral("noiseType"), clean.noiseType);
    obj.insert(QStringLiteral("noiseAmplitude"), clean.noiseAmplitude);
    obj.insert(QStringLiteral("customYtDlpPath"), clean.customYtDlpPath);
    obj.insert(QStringLiteral("customFfmpegPath"), clean.customFfmpegPath);
    obj.insert(QStringLiteral("darkMode"), clean.darkMode);
    obj.insert(QStringLiteral("windowWidth"), clean.windowWidth);
    obj.insert(QStringLiteral("windowHeight"), clean.windowHeight);

    QSaveFile saveFile(m_filePath);
    if (!saveFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Không thể mở file cấu hình để ghi.");
        }
        return false;
    }

    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    if (saveFile.write(payload) != payload.size() || !saveFile.commit()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Không thể lưu nguyên tử file cấu hình.");
        }
        return false;
    }

    return true;
}
