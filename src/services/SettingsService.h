#pragma once

#include "core/ScanTypes.h"

#include <QJsonObject>
#include <QString>

struct AppSettings {
    static constexpr int kCurrentSchemaVersion = 2;

    int schemaVersion{kCurrentSchemaVersion};
    QString outputRoot;
    QString lastUrl;
    QString lastChannelId;
    int scanLimit{20};
    CookieBrowser cookieBrowser{CookieBrowser::None};
    bool createChannelFolder{true};
    bool archiveEnabled{true};
    bool audioNoiseEnabled{false};
    QString noiseType{QStringLiteral("white")};
    double noiseAmplitude{0.03};
    QString customYtDlpPath;
    QString customFfmpegPath;
    bool darkMode{false};
    int windowWidth{1180};
    int windowHeight{760};

    static AppSettings defaults();
};

struct SettingsLoadResult {
    bool loadedFromDisk{false};
    bool migrated{false};
    int previousSchemaVersion{0};
    AppSettings settings;
    QString warningMessage;
};

class SettingsService final
{
public:
    explicit SettingsService(const QString &customFilePath = QString());

    QString settingsFilePath() const;
    void setSettingsFilePath(const QString &filePath);

    SettingsLoadResult load() const;
    bool save(const AppSettings &settings, QString *errorOut = nullptr) const;

    static AppSettings sanitizeAndValidate(const AppSettings &raw);
    static QJsonObject migrateToCurrentSchema(const QJsonObject &rawObj,
                                              bool *wasMigrated = nullptr,
                                              int *oldVersionOut = nullptr);
    static QString defaultSettingsFilePath();

private:
    QString m_filePath;
};
