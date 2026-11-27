#pragma once

#include "core/ScanTypes.h"

#include <QString>

struct DownloadOptions {
    QString outputRoot;
    bool createChannelFolder{true};
    bool archiveEnabled{true};
    CookieBrowser cookieBrowser{CookieBrowser::None};
    QString formatSelector{QStringLiteral("mp4/best")};
    bool audioNoiseEnabled{false};
    QString noiseType{QStringLiteral("white")};
    double noiseAmplitude{0.03};
    int taskTimeoutMs{600000}; // 10 minutes per video default
};
